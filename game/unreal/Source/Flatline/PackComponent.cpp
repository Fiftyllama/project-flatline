#include "PackComponent.h"

#include "Brain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Device.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "WeaponComponent.h"
#include "TimerManager.h"
#include "FlatlineMovement.h"
#include "CareComponent.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "FlatlineGameMode.h"
#include "Net/UnrealNetwork.h"
#include "Round.h"
#include "Theatre.h"

using namespace Flatline;

namespace
{
	const Content::FItemSpec& SpecOf(FName Item) { return Content::GetMedicalTables()->Items.FindChecked(Item); }
}

/** Working in a menu moves neither feet nor eyes, but it is not idling. */
static void NoteActive(const AFlatlineCharacter& Me)
{
	if (AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(Me.GetPlayerState()))
	{
		Player->LastActive = Me.GetWorld()->GetTimeSeconds();
	}
}

FPackItem FPackItem::Make(FName Item, int32 Count)
{
	const Content::FItemSpec& Spec = SpecOf(Item);
	FPackItem New;
	New.Item = Item;
	New.Count = Count;
	New.Rounds = Spec.Holds;
	if (Spec.IsPart())
	{
		New.Parts.AddDefaulted_GetRef().Item = Item;
	}
	if (Spec.Gun >= 0)
	{
		New.bMag = New.bChambered = true;
		New.Rounds = Content::GetMedicalTables()->Weapons[Spec.Gun].Magazine - 1; // one is in the chamber
	}
	return New;
}

bool FPackItem::Chamber()
{
	if (bChambered || Rounds == 0)
	{
		return false;
	}
	--Rounds;
	bChambered = true;
	return true;
}

FIntRect FPackItem::GetArea() const
{
	const FIntPoint Size = SpecOf(Item).Size;
	const FIntPoint At(X, Y);
	return FIntRect(At, At + (bTurned ? FIntPoint(Size.Y, Size.X) : Size));
}

int32 FPackGrid::At(const TArray<FPackItem>& Items, FIntPoint Cell)
{
	return Items.IndexOfByPredicate([&](const FPackItem& Item) { return Item.GetArea().Contains(Cell); });
}

bool FPackGrid::Fits(const TArray<FPackItem>& Items, const FPackItem& Item, int32 Ignore)
{
	const FIntPoint Grid = Content::GetMedicalTables()->PackGrid;
	const FIntRect Area = Item.GetArea();
	if (Area.Min.X < 0 || Area.Min.Y < 0 || Area.Max.X > Grid.X || Area.Max.Y > Grid.Y)
	{
		return false;
	}
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FIntRect Other = Items[i].GetArea();
		if (i != Ignore && Area.Min.X < Other.Max.X && Other.Min.X < Area.Max.X && Area.Min.Y < Other.Max.Y && Other.Min.Y < Area.Max.Y)
		{
			return false;
		}
	}
	return true;
}

int32 FPackGrid::Add(TArray<FPackItem>& Items, FName Item, int32 Count)
{
	const int32 Stack = SpecOf(Item).Stack;
	for (FPackItem& Existing : Items)
	{
		if (Existing.Item == Item)
		{
			const int32 Moved = FMath::Clamp(Stack - Existing.Count, 0, Count);
			Existing.Count += Moved;
			Count -= Moved;
		}
	}
	while (Count > 0)
	{
		const FPackItem New = FPackItem::Make(Item, FMath::Min(Count, Stack));
		if (!Place(Items, New))
		{
			return Count;
		}
		Count -= New.Count;
	}
	return 0;
}

bool FPackGrid::Place(TArray<FPackItem>& Items, FPackItem New)
{
	const FIntPoint Grid = Content::GetMedicalTables()->PackGrid;
	for (const bool bTurned : { false, true })
	{
		for (int32 Cell = 0; Cell < Grid.X * Grid.Y; ++Cell)
		{
			New.X = Cell % Grid.X;
			New.Y = Cell / Grid.X;
			New.bTurned = bTurned;
			if (Fits(Items, New))
			{
				Items.Add(New);
				return true;
			}
		}
	}
	return false;
}

bool FPackGrid::StoreOrgan(TArray<FPackItem>& Items, const FOrganPart& Part)
{
	for (FPackItem& Entry : Items)
	{
		if (!SpecOf(Part.Item).Limb && Entry.Parts.Num() < SpecOf(Entry.Item).Cools)
		{
			Entry.Parts.Add(Part);
			return true;
		}
	}
	FPackItem Loose;
	Loose.Item = Part.Item;
	Loose.Count = 1;
	Loose.Parts = { Part };
	return Place(Items, Loose);
}

const FOrganPart* FPackGrid::Freshest(const TArray<FPackItem>& Items, FName Item)
{
	const FOrganPart* Best = nullptr;
	for (const FPackItem& Entry : Items)
	{
		for (const FOrganPart& Part : Entry.Parts)
		{
			Best = Part.Item == Item && (!Best || Part.Damage < Best->Damage) ? &Part : Best;
		}
	}
	return Best;
}

bool FPackGrid::TakeOrgan(TArray<FPackItem>& Items, FName Item, FOrganPart& OutPart)
{
	const FOrganPart* Best = Freshest(Items, Item);
	for (int32 i = 0; Best && i < Items.Num(); ++i)
	{
		for (int32 j = 0; j < Items[i].Parts.Num(); ++j)
		{
			if (&Items[i].Parts[j] == Best)
			{
				OutPart = *Best;
				Items[i].Parts.RemoveAt(j);
				if (SpecOf(Items[i].Item).Cools == 0)
				{
					Items.RemoveAt(i);
				}
				return true;
			}
		}
	}
	return false;
}

void FPackItem::Decay(double Seconds)
{
	if (Parts.IsEmpty() || SpecOf(Item).Cools > 0 || SpecOf(Item).Limb)
	{
		return;
	}
	for (FOrganPart& Part : Parts)
	{
		Part.Damage = FMath::Min(100.0, Part.Damage + Content::GetMedicalTables()->Config.OrganDecayPerMin * Seconds / 60.0);
	}
}

bool FPackGrid::Take(TArray<FPackItem>& Items, FName Item)
{
	// Use up the smallest stack first so places free up.
	int32 Best = INDEX_NONE;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		if (Items[i].Item == Item && (Best == INDEX_NONE || Items[i].Count < Items[Best].Count))
		{
			Best = i;
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	if (--Items[Best].Count == 0)
	{
		Items.RemoveAt(Best);
	}
	return true;
}

int32 FPackGrid::Count(const TArray<FPackItem>& Items, FName Item)
{
	int32 Total = 0;
	for (const FPackItem& Entry : Items)
	{
		Total += Entry.Item == Item ? Entry.Count : 0;
		if (Entry.Item != Item)
		{
			for (const FOrganPart& Part : Entry.Parts) // in a cooler
			{
				Total += Part.Item == Item ? 1 : 0;
			}
		}
	}
	return Total;
}

void FPackGrid::Put(TArray<FPackItem>& Items, FPackItem& Stack)
{
	const Content::FItemSpec& Spec = SpecOf(Stack.Item);
	if (Spec.IsPart())
	{
		Stack.Count = StoreOrgan(Items, Stack.Parts[0]) ? 0 : 1;
	}
	else if (Spec.Stack > 1)
	{
		Stack.Count = Add(Items, Stack.Item, Stack.Count);
	}
	else
	{
		Stack.Count = Place(Items, Stack) ? 0 : 1; // carries its own state
	}
}

void FPackGrid::PutAt(TArray<FPackItem>& Items, FPackItem& Stack, FIntPoint Cell, bool bTurned)
{
	const Content::FItemSpec& Spec = SpecOf(Stack.Item);
	if (const int32 Under = At(Items, Cell); Under != INDEX_NONE)
	{
		FPackItem& There = Items[Under];
		if (There.Item == Stack.Item && Spec.Stack > 1)
		{
			const int32 Moved = FMath::Min<int32>(Spec.Stack - There.Count, Stack.Count);
			There.Count += Moved;
			Stack.Count -= Moved;
			return;
		}
		if (!Spec.Organs.IsEmpty() && There.Parts.Num() < SpecOf(There.Item).Cools)
		{
			There.Parts.Add(Stack.Parts[0]);
			Stack.Count = 0;
			return;
		}
	}
	FPackItem New = Stack;
	New.X = Cell.X;
	New.Y = Cell.Y;
	New.bTurned = bTurned;
	if (Fits(Items, New))
	{
		Items.Add(New);
		Stack.Count = 0;
	}
}

int32 FPackGrid::BestMag(const TArray<FPackItem>& Items, FName Mag)
{
	int32 Best = INDEX_NONE;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		if (Items[i].Item == Mag && Items[i].Rounds > (Best == INDEX_NONE ? 0 : Items[Best].Rounds))
		{
			Best = i;
		}
	}
	return Best;
}

bool FPackGrid::FillOne(TArray<FPackItem>& Items)
{
	FPackItem* Mag = Items.FindByPredicate([](const FPackItem& Entry) { return Entry.Filling != 0; });
	if (!Mag || Mag->Rounds >= SpecOf(Mag->Item).Holds)
	{
		return false;
	}
	int32 Source = INDEX_NONE;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const Content::FItemSpec& Spec = SpecOf(Items[i].Item);
		if (Spec.IsRounds() && Spec.Calibre == SpecOf(Mag->Item).Calibre && (Source == INDEX_NONE || Spec.Stack < SpecOf(Items[Source].Item).Stack))
		{
			Source = i; // loose rounds hold less than a pack, so they go first
		}
	}
	if (Source == INDEX_NONE)
	{
		return false;
	}
	++Mag->Rounds;
	if (--Items[Source].Count == 0)
	{
		Items.RemoveAt(Source);
	}
	return true;
}

bool FPackGrid::EmptyOne(TArray<FPackItem>& Items)
{
	const int32 Mag = Items.IndexOfByPredicate([](const FPackItem& Entry) { return Entry.Filling != 0; });
	if (Mag == INDEX_NONE || Items[Mag].Rounds == 0)
	{
		return false;
	}
	FName Loose;
	for (const auto& Entry : Content::GetMedicalTables()->Items)
	{
		if (Entry.Value.IsRounds() && Entry.Value.Calibre == SpecOf(Items[Mag].Item).Calibre && (Loose.IsNone() || Entry.Value.Stack < SpecOf(Loose).Stack))
		{
			Loose = Entry.Key;
		}
	}
	if (Loose.IsNone() || Add(Items, Loose, 1) > 0)
	{
		return false;
	}
	--Items[Mag].Rounds;
	return true;
}

// ---- Pickup ----

AItemPickup::AItemPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1;
	bReplicates = true;
	bAlwaysRelevant = false;
	SetNetUpdateFrequency(5);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(Mesh);
}

void AItemPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AItemPickup, Stack);
}

void AItemPickup::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.7f, 0.5f));
		Mesh->SetMaterial(0, Material);
		Mesh->SetWorldScale3D(FVector(0.18, 0.24, 0.1));
		if (!Stack.Item.IsNone() && SpecOf(Stack.Item).Gun >= 0)
		{
			Mesh->SetWorldScale3D(FVector(0.05, 0.2 * SpecOf(Stack.Item).Size.X, 0.08));
			Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.03f, 0.03f, 0.035f));
		}
		if (const TOptional<Medical::ERegion> Limb = Stack.Item.IsNone() ? TOptional<Medical::ERegion>() : SpecOf(Stack.Item).Limb)
		{
			const bool bArm = *Limb == Medical::ERegion::ArmL || *Limb == Medical::ERegion::ArmR;
			Mesh->SetWorldScale3D(bArm ? FVector(0.12, 0.65, 0.12) : FVector(0.16, 0.85, 0.16));
			Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.19f, 0.18f, 0.11f));
		}
	}
}

void AItemPickup::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (HasAuthority())
	{
		Stack.Decay(DeltaTime);
	}
}

// ---- Component ----

UPackComponent::UPackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 1;
	SetIsReplicatedByDefault(true);
	Guns.SetNum(2);
}

void UPackComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPackComponent, Items, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPackComponent, Searched, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPackComponent, WorkDone, COND_OwnerOnly);
	DOREPLIFETIME(UPackComponent, Role);
}

void UPackComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		Restock();
	}
}

void UPackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed && GetOwner()->HasAuthority())
	{
		DropMinds(); // the carrier left the game
	}
	Super::EndPlay(Reason);
}

void UPackComponent::DropMinds()
{
	for (int32 i = Items.Num() - 1; i >= 0; --i)
	{
		for (int32 j = Items[i].Parts.Num() - 1; j >= 0; --j)
		{
			if (Items[i].Parts[j].Mind)
			{
				DropPart(Items[i].Parts[j]);
				Items[i].Parts.RemoveAt(j);
			}
		}
		if (SpecOf(Items[i].Item).IsPart() && Items[i].Parts.IsEmpty())
		{
			Items.RemoveAt(i);
		}
	}
}

ABrainStorage* UPackComponent::FindStorage() const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	for (TActorIterator<ABrainStorage> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Me->GetPose().Feet) < Content::GetMedicalTables()->CareReachCm)
		{
			return *It;
		}
	}
	return nullptr;
}

void UPackComponent::ServerStoreBrains_Implementation()
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	ABrainStorage* Storage = FindStorage();
	FOrganPart Brain;
	while (Storage && CanHandleItems() && TakeOrgan(TEXT("brain"), Brain))
	{
		Storage->Brains.Add(Brain);
	}
}

void UPackComponent::ServerTakeBrain_Implementation(uint8 Index)
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	ABrainStorage* Storage = FindStorage();
	if (Storage && CanHandleItems() && Storage->Brains.IsValidIndex(Index) && ABrainStorage::IsReady(Storage->Brains[Index])
		&& FPackGrid::StoreOrgan(Items, Storage->Brains[Index]))
	{
		Storage->Brains.RemoveAt(Index);
	}
}

void UPackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner()->HasAuthority())
	{
		for (FPackItem& Item : Items)
		{
			Item.Decay(DeltaTime);
		}
	}
}

void UPackComponent::ReceiveOrgan(const FOrganPart& Part)
{
	if (!FPackGrid::StoreOrgan(Items, Part))
	{
		DropPart(Part);
	}
}

void UPackComponent::DropPart(const FOrganPart& Part)
{
	FPackItem Loose;
	Loose.Item = Part.Item;
	Loose.Count = 1;
	Loose.Parts = { Part };
	DropStack(Loose);
}

void UPackComponent::DropBeside(const FOrganPart& Part, bool bRight)
{
	FPackItem Loose;
	Loose.Item = Part.Item;
	Loose.Count = 1;
	Loose.Parts = { Part };
	DropStack(Loose, GetOwner()->GetActorRightVector() * (bRight ? 75 : -75));
}

FOrganPart FOrganPart::FromLimb(FName Item, const Medical::FLimbState& Limb)
{
	FOrganPart Part;
	Part.Item = Item;
	Part.Damage = Limb.Brute;
	Part.Burn = Limb.Burn;
	Part.Bone = Limb.BoneDamage;
	Part.bBroken = Limb.bFractured;
	return Part;
}

int32 UPackComponent::CountUsable(FName Item) const
{
	int32 Total = Count(Item);
	if (SpecOf(Item).Limb)
	{
		for (const AItemPickup* Pickup : GetReachablePickups())
		{
			Total += Pickup->Stack.Item == Item ? 1 : 0;
		}
	}
	return Total;
}

const FOrganPart* UPackComponent::FindPart(FName Item) const
{
	if (const FOrganPart* Carried = FPackGrid::Freshest(Items, Item))
	{
		return Carried;
	}
	if (SpecOf(Item).Limb)
	{
		for (const AItemPickup* Pickup : GetReachablePickups())
		{
			if (Pickup->Stack.Item == Item && !Pickup->Stack.Parts.IsEmpty())
			{
				return &Pickup->Stack.Parts[0];
			}
		}
	}
	return nullptr;
}

bool UPackComponent::TakeLimb(FName Item, FOrganPart& OutPart)
{
	if (TakeOrgan(Item, OutPart))
	{
		return true;
	}
	for (AItemPickup* Pickup : GetReachablePickups())
	{
		if (Pickup->Stack.Item == Item && !Pickup->Stack.Parts.IsEmpty() && !Pickup->IsActorBeingDestroyed())
		{
			OutPart = Pickup->Stack.Parts[0];
			Pickup->Destroy();
			return true;
		}
	}
	return false;
}

// ---- Moving items ----

bool UPackComponent::CanSearch(const AFlatlineCharacter* Body) const
{
	return Body && Body != GetOwner() && (!Body->GetMedical()->IsConscious() || Body->IsAbsent()) && CastChecked<AFlatlineCharacter>(GetOwner())->GetCare()->CanReach(Body);
}

void UPackComponent::ServerTransfer_Implementation(FItemPlace From, FItemPlace To)
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	NoteActive(*Me);
	Me->GetHaul()->BreakFree();
	AItemPickup* Pickup = Cast<AItemPickup>(From.Holder);
	AFlatlineCharacter* Body = Cast<AFlatlineCharacter>(From.Holder);
	const bool bOther = Body && Body != Me;
	if (!CanHandleItems() || (From.Holder && !Pickup && !Body) || (bOther && !CanSearch(Body)) || (Pickup && (!CanReach(Pickup) || Pickup->IsActorBeingDestroyed())))
	{
		return;
	}

	// Lift it.
	UPackComponent& Source = bOther ? *Body->GetPack() : *this;
	const bool bSlot = !Pickup && From.IsSlot();
	const int32 Slot = From.Index == FItemPlace::Sidearm ? 1 : 0;
	if (!Pickup && (bSlot ? Source.Guns[Slot].Item.IsNone() : !Source.Items.IsValidIndex(From.Index)))
	{
		return;
	}
	FPackItem& Origin = Pickup ? Pickup->Stack : bSlot ? Source.Guns[Slot] : Source.Items[From.Index];
	const bool bPart = From.Part >= 0;
	if (bPart && (!Origin.Parts.IsValidIndex(From.Part) || SpecOf(Origin.Item).Cools == 0))
	{
		return;
	}
	FPackItem Stack = Origin;
	if (bPart)
	{
		Stack = FPackItem();
		Stack.Item = Origin.Parts[From.Part].Item;
		Stack.Count = 1;
		Stack.Parts = { Origin.Parts[From.Part] };
		Origin.Parts.RemoveAt(From.Part);
	}
	else if (bSlot)
	{
		Origin = FPackItem();
	}
	else if (!Pickup)
	{
		Source.Items.RemoveAt(From.Index);
	}
	Stack.Filling = 0;

	// Put it down, and whatever did not go back where it was.
	const FPackItem Lifted = Stack;
	PutInto(Stack, To);
	if (Pickup)
	{
		if (bPart && Stack.Count > 0) Pickup->Stack.Parts.Insert(Lifted.Parts[0], From.Part);
		if (!bPart) Pickup->Stack.Count = Stack.Count;
		if (Pickup->Stack.Count == 0) Pickup->Destroy();
	}
	else if (Stack.Count > 0)
	{
		if (bPart) Source.Items[From.Index].Parts.Insert(Lifted.Parts[0], From.Part);
		else if (bSlot) Source.Guns[Slot] = Stack;
		else Source.Items.Insert(Stack, From.Index);
	}
	if (bSlot || To.IsSlot() || SpecOf(Lifted.Item).Gun >= 0)
	{
		SyncGuns();
		if (bOther) Source.SyncGuns();
	}
	if (bOther) StepSearch();
}

void UPackComponent::PutInto(FPackItem& Stack, const FItemPlace& To)
{
	const int32 Gun = SpecOf(Stack.Item).Gun;
	const int32 Fits = Gun >= 0 ? Content::GetMedicalTables()->Weapons[Gun].Slot : INDEX_NONE;
	if (To.Index == FItemPlace::Ground)
	{
		DropStack(Stack);
		Stack.Count = 0;
	}
	else if (To.IsSlot())
	{
		if (Fits != (To.Index == FItemPlace::Sidearm ? 1 : 0))
		{
			return;
		}
		// The gun that was there goes into the pack, or to the ground.
		FPackItem Old = Guns[Fits];
		Guns[Fits] = Stack;
		Stack.Count = 0;
		if (!Old.Item.IsNone())
		{
			FPackGrid::Put(Items, Old);
			if (Old.Count > 0) DropStack(Old);
		}
	}
	else if (To.X >= 0)
	{
		FPackGrid::PutAt(Items, Stack, FIntPoint(To.X, To.Y), To.bTurned);
	}
	else if (Fits != INDEX_NONE && Guns[Fits].Item.IsNone())
	{
		Guns[Fits] = Stack;
		Stack.Count = 0;
	}
	else
	{
		FPackGrid::Put(Items, Stack);
	}
}

void UPackComponent::Move(uint8 Index, int8 X, int8 Y, bool bTurned)
{
	FItemPlace From, To;
	From.Index = Index;
	To.X = X;
	To.Y = Y;
	To.bTurned = bTurned;
	ServerTransfer(From, To);
}

void UPackComponent::Drop(uint8 Index)
{
	FItemPlace From, To;
	From.Index = Index;
	To.Index = FItemPlace::Ground;
	ServerTransfer(From, To);
}

void UPackComponent::PickUp(AItemPickup* Pickup)
{
	FItemPlace From;
	From.Holder = Pickup;
	if (Pickup) ServerTransfer(From, FItemPlace());
}

void UPackComponent::TakeFrom(AFlatlineCharacter* Body, uint8 Index)
{
	FItemPlace From;
	From.Holder = Body;
	From.Index = Index;
	if (Body) ServerTransfer(From, FItemPlace());
}

void UPackComponent::Cooler(uint8 Index)
{
	if (!Items.IsValidIndex(Index) || Items[Index].Parts.IsEmpty())
	{
		return;
	}
	FItemPlace From, To;
	From.Index = Index;
	if (SpecOf(Items[Index].Item).Cools > 0)
	{
		// Out, and next to it: a free place has to be named, or it would go straight back in.
		FPackItem Loose = FPackItem::Make(Items[Index].Parts.Last().Item);
		TArray<FPackItem> Trial = Items;
		if (!FPackGrid::Place(Trial, Loose))
		{
			return;
		}
		From.Part = Items[Index].Parts.Num() - 1;
		To.X = Trial.Last().X;
		To.Y = Trial.Last().Y;
		To.bTurned = Trial.Last().bTurned;
	}
	ServerTransfer(From, To);
}

void UPackComponent::Receive(FPackItem Stack)
{
	PutInto(Stack, FItemPlace());
	if (Stack.Count > 0)
	{
		DropStack(Stack);
	}
	SyncGuns();
}

void UPackComponent::Clear()
{
	Items.Reset();
	Guns.Reset();
	Guns.SetNum(2);
	SyncGuns();
}

void UPackComponent::Equip(FName Gun)
{
	const int32 Slot = Content::GetMedicalTables()->Weapons[SpecOf(Gun).Gun].Slot;
	Guns[Slot] = FPackItem::Make(Gun);
	CastChecked<AFlatlineCharacter>(GetOwner())->GetWeapon()->Hold(Slot);
	SyncGuns();
}

void UPackComponent::ServerGive_Implementation(FName Gun)
{
#if !UE_BUILD_SHIPPING
	if (const Content::FItemSpec* Spec = Content::GetMedicalTables()->Items.Find(Gun); Spec && Spec->Gun >= 0)
	{
		Equip(Gun);
	}
#endif
}

void UPackComponent::SyncGuns()
{
	if (GetOwner()->HasAuthority() && GetOwner()->GetNetConnection())
	{
		ClientGuns(Guns);
	}
}

void UPackComponent::ClientGuns_Implementation(const TArray<FPackItem>& NewGuns)
{
	if (!GetOwner()->HasAuthority() && NewGuns.Num() == Guns.Num())
	{
		Guns = NewGuns;
	}
}

// ---- Turrets and cameras ----

ADevice* UPackComponent::FindDevice() const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	ADevice* Best = nullptr;
	double Nearest = Content::GetMedicalTables()->CareReachCm;
	for (TActorIterator<ADevice> It(GetWorld()); It; ++It)
	{
		const double Distance = FVector::Dist2D(It->GetActorLocation(), Me->GetPose().Feet);
		if (It->Side == Me->GetSide() && Distance < Nearest)
		{
			Nearest = Distance;
			Best = *It;
		}
	}
	return Best;
}

bool UPackComponent::FindSpot(FVector& OutGround) const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineSpot), false, Me);
	const FVector From = Me->GetPose().Feet + FVector(0, 0, 60);
	const FVector To = From + FRotator(0, Me->GetActorRotation().Yaw, 0).Vector() * 110;
	FHitResult Hit;
	if (GetWorld()->LineTraceTestByChannel(From, To, ECC_Visibility, Params) || !GetWorld()->LineTraceSingleByChannel(Hit, To, To - FVector(0, 0, 120), ECC_Visibility, Params) || Hit.ImpactNormal.Z < 0.85)
	{
		return false;
	}
	OutGround = Hit.Location;
	return !GetWorld()->OverlapBlockingTestByChannel(OutGround + FVector(0, 0, 75), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeBox(FVector(30, 30, 60)), Params);
}

void UPackComponent::ClientNote_Implementation(const FString& Text)
{
	Note = Text;
	NoteUntil = GetWorld()->GetTimeSeconds() + 4;
}

const FString& UPackComponent::GetNote() const
{
	static const FString None;
	return GetWorld()->GetTimeSeconds() < NoteUntil ? Note : None;
}

double UPackComponent::GetWorkLeft() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return WorkDone > 0 && State ? FMath::Max(0.01, WorkDone - State->GetServerWorldTimeSeconds()) : 0;
}

void UPackComponent::ServerDeploy_Implementation(uint8 Index)
{
	FVector Ground;
	if (!Items.IsValidIndex(Index) || !SpecOf(Items[Index].Item).bDevice)
	{
		return;
	}
	if (!FindSpot(Ground))
	{
		ClientNote(TEXT("No free, level ground in front of you"));
		return;
	}
	BeginWork(Items[Index].Item, nullptr);
}

void UPackComponent::ServerPackUp_Implementation(ADevice* Device)
{
	if (Device && Device == FindDevice() && !Device->bFixed)
	{
		if (Device->bManned)
		{
			ClientNote(TEXT("Someone is using it"));
			return;
		}
		BeginWork(Device->Item, Device);
	}
}

void UPackComponent::BeginWork(FName Item, ADevice* Device)
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	NoteActive(*Me);
	Me->GetHaul()->BreakFree();
	if (!CanHandleItems() || !Me->GetWeapon()->HandsFree())
	{
		return;
	}
	StopFilling();
	WorkItem = Item;
	WorkDevice = Device;
	WorkFrom = Me->GetActorLocation();
	WorkDone = GetWorld()->GetTimeSeconds() + Content::GetMedicalTables()->Devices.FindChecked(Item).SetupSec;
	GetWorld()->GetTimerManager().SetTimer(WorkTimer, this, &UPackComponent::StepWork, 0.1f, true);
}

void UPackComponent::StepWork()
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	const bool bMoved = FVector::Dist2D(Me->GetActorLocation(), WorkFrom) > Content::GetMedicalTables()->CareMoveToleranceCm;
	const bool bDone = GetWorld()->GetTimeSeconds() >= WorkDone;
	if (CanHandleItems() && !bMoved && Me->GetWeapon()->HandsFree() && !bDone)
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(WorkTimer);
	WorkDone = 0;
	if (!bDone || bMoved || !CanHandleItems())
	{
		ClientNote(TEXT("Interrupted"));
		return;
	}
	if (WorkDevice.IsExplicitlyNull())
	{
		const int32 Index = Items.IndexOfByPredicate([this](const FPackItem& Entry) { return Entry.Item == WorkItem; });
		FVector Ground;
		if (Index != INDEX_NONE && FindSpot(Ground))
		{
			ADevice::Place(*GetWorld(), Items[Index], Me->GetSide(), Ground, Me->GetActorRotation().Yaw, false);
			Items.RemoveAt(Index);
		}
	}
	else if (ADevice* Device = WorkDevice.Get(); Device && !Device->bManned && !Device->IsActorBeingDestroyed())
	{
		const FPackItem Stack = Device->ToItem();
		Device->Destroy();
		Receive(Stack);
	}
}

void UPackComponent::ServerLoad_Implementation(ADevice* Device)
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	const Content::FWeaponSpec* Gun = Device && Device == FindDevice() ? Device->GetGun() : nullptr;
	if (!Gun || !CanHandleItems() || !Me->GetWeapon()->HandsFree())
	{
		return;
	}
	NoteActive(*Me);
	const int32 Best = FPackGrid::BestMag(Items, Gun->Mag);
	if (Best == INDEX_NONE || (Device->bMag && Items[Best].Rounds <= Device->Rounds))
	{
		ClientNote(FString::Printf(TEXT("You have no fuller %s"), *SpecOf(Gun->Mag).Name));
		return;
	}
	StopFilling();
	const uint8 Fresh = Items[Best].Rounds;
	if (Device->bMag) Items[Best].Rounds = Device->Rounds;
	else Items.RemoveAt(Best);
	Device->Rounds = Fresh;
	Device->bMag = true;
	Device->ReadyAt = GetWorld()->GetTimeSeconds() + Gun->ReloadSec;
}

// ---- Searching ----

void UPackComponent::ServerSearch_Implementation(AFlatlineCharacter* Body)
{
	Searched = FSearched();
	if (CanHandleItems() && CanSearch(Body))
	{
		Searched.Body = Body;
		GetWorld()->GetTimerManager().SetTimer(SearchTimer, this, &UPackComponent::StepSearch, 0.25f, true);
		StepSearch();
	}
	else
	{
		GetWorld()->GetTimerManager().ClearTimer(SearchTimer);
	}
}

void UPackComponent::StepSearch()
{
	if (!CanHandleItems() || !CanSearch(Searched.Body))
	{
		Searched = FSearched();
		GetWorld()->GetTimerManager().ClearTimer(SearchTimer);
		return;
	}
	Searched.Items = Searched.Body->GetPack()->Items;
	Searched.Guns = Searched.Body->GetPack()->Guns;
}

// ---- Ammunition ----

bool UPackComponent::SwapMag(int32 Slot)
{
	FPackItem& Gun = Guns[Slot];
	const int32 Kind = Gun.Item.IsNone() ? INDEX_NONE : SpecOf(Gun.Item).Gun;
	const int32 Best = Kind == INDEX_NONE ? INDEX_NONE : FPackGrid::BestMag(Items, Content::GetMedicalTables()->Weapons[Kind].Mag);
	if (Best == INDEX_NONE || (Gun.bMag && Items[Best].Rounds <= Gun.Rounds))
	{
		return false;
	}
	const uint8 Fresh = Items[Best].Rounds;
	if (GetOwner()->HasAuthority())
	{
		StopFilling();
		if (Gun.bMag) Items[Best].Rounds = Gun.Rounds; // the old one takes its place
		else Items.RemoveAt(Best);
	}
	Gun.Rounds = Fresh;
	Gun.bMag = true;
	return true;
}

void UPackComponent::StopFilling()
{
	for (FPackItem& Entry : Items)
	{
		Entry.Filling = 0;
	}
	GetWorld()->GetTimerManager().ClearTimer(FillTimer);
}

void UPackComponent::ServerFill_Implementation(uint8 Index, int8 Way)
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	NoteActive(*Me);
	Me->GetHaul()->BreakFree();
	StopFilling();
	if (Way != 0 && Items.IsValidIndex(Index) && SpecOf(Items[Index].Item).Holds > 0)
	{
		Items[Index].Filling = Way > 0 ? 1 : -1;
		GetWorld()->GetTimerManager().SetTimer(FillTimer, this, &UPackComponent::StepFilling, Content::GetMedicalTables()->FillSec, true);
	}
}

void UPackComponent::StepFilling()
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	const FPackItem* Mag = Items.FindByPredicate([](const FPackItem& Entry) { return Entry.Filling != 0; });
	const bool bHands = CanHandleItems() && Me->GetWeapon()->HandsFree() && !Me->GetHaul()->IsHauling() && !Me->GetFlatlineMovement()->IsSprinting() && Me->GetMedical()->GetVitals().Arms == 2;
	if (!Mag || !bHands || !(Mag->Filling > 0 ? FPackGrid::FillOne(Items) : FPackGrid::EmptyOne(Items)))
	{
		StopFilling();
	}
}

int32 UPackComponent::GetTier() const
{
	return Content::GetMedicalTables()->Roles[Role].Tier;
}

void UPackComponent::Restock()
{
	DropMinds();
	Items.Reset();
	Guns.Reset();
	Guns.SetNum(2);
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	for (const FName Gun : Tables.Roles[Role].Guns)
	{
		Guns[Tables.Weapons[SpecOf(Gun).Gun].Slot] = FPackItem::Make(Gun);
	}
	for (const TPair<FName, int32>& Entry : Tables.Roles[Role].Kit)
	{
		FPackGrid::Add(Items, Entry.Key, Entry.Value);
	}
	CastChecked<AFlatlineCharacter>(GetOwner())->GetWeapon()->Hold(Guns[0].Item.IsNone() ? 1 : 0);
	SyncGuns();
}

bool UPackComponent::CanHandleItems() const
{
	return CastChecked<AFlatlineCharacter>(GetOwner())->GetMedical()->IsConscious();
}

bool UPackComponent::CanReach(const AItemPickup* Pickup) const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	return Pickup && FVector::Dist(Pickup->GetActorLocation(), Me->GetPose().Feet) < Content::GetMedicalTables()->CareReachCm;
}

TArray<AItemPickup*> UPackComponent::GetReachablePickups() const
{
	TArray<AItemPickup*> Found;
	for (TActorIterator<AItemPickup> It(GetWorld()); It; ++It)
	{
		if (CanReach(*It) && !It->Stack.Item.IsNone())
		{
			Found.Add(*It);
		}
	}
	return Found;
}

ASupplyCabinet* UPackComponent::FindCabinet() const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Me->GetPose().Feet) < Content::GetMedicalTables()->CareReachCm)
		{
			return *It;
		}
	}
	return nullptr;
}

AActor* UPackComponent::FindStation() const
{
	const FVector Feet = CastChecked<AFlatlineCharacter>(GetOwner())->GetPose().Feet;
	AActor* Best = nullptr;
	double Nearest = Content::GetMedicalTables()->CareReachCm;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsA<ASupplyCabinet>() && !It->IsA<ABrainStorage>() && !It->IsA<AMachine>())
		{
			continue;
		}
		const double Distance = FVector::Dist2D(It->GetActorLocation(), Feet);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Best = *It;
		}
	}
	return Best;
}

FString UPackComponent::WhyNotBuy(uint8 MachineSide, int32 Price) const
{
	if (MachineSide == 0)
	{
		return FString(); // training range
	}
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	const AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(Me->GetPlayerState());
	if (!Player || Me->GetSide() != MachineSide) return TEXT("This belongs to the enemy");
	if (!Content::GetMedicalTables()->Roles[Role].bSpends && !Player->bActing) return TEXT("Only the quartermaster can spend points");
	return Player->Pool < Price ? TEXT("Not enough points") : FString();
}

void UPackComponent::ServerStandIn_Implementation()
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	const AActor* Station = FindStation();
	const ASupplyCabinet* Cabinet = Cast<ASupplyCabinet>(Station);
	const AMachine* Machine = Cast<AMachine>(Station);
	const uint8 Owner = Cabinet ? Cabinet->Side : Machine ? Machine->Side : 0;
	AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(Me->GetPlayerState());
	if (Player && Owner && Owner == Me->GetSide() && CanHandleItems())
	{
		Player->LastActive = GetWorld()->GetTimeSeconds();
		GetWorld()->GetAuthGameMode<AFlatlineGameMode>()->StandIn(*Player);
	}
}

void UPackComponent::ServerOrder_Implementation(AMachine* Machine, FName Item)
{
	AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	NoteActive(*Me);
	Me->GetHaul()->BreakFree();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	if (!Machine || Machine->IsBusy() || !CanHandleItems() || FVector::Dist2D(Machine->GetActorLocation(), Me->GetPose().Feet) >= Tables.CareReachCm)
	{
		return;
	}
	const int32* Price = Machine->Kind == EMachine::Bodies ? (Item == TEXT("body") ? &Tables.BodyPrice : nullptr) : Tables.Printed.Find(Item);
	if (Price && WhyNotBuy(Machine->Side, *Price).IsEmpty() && (Machine->Side == 0 || GetWorld()->GetAuthGameMode<AFlatlineGameMode>()->Spend(Machine->Side, *Price)))
	{
		Machine->Start(Item);
	}
}

void UPackComponent::ServerTakeSupply_Implementation(FName Item)
{
	NoteActive(*CastChecked<AFlatlineCharacter>(GetOwner()));
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const ASupplyCabinet* Cabinet = FindCabinet();
	if (!CanHandleItems() || !Cabinet || !Tables.Items.Contains(Item) || Item == TEXT("brain")) // no machine or shelf makes brains
	{
		return;
	}
	if (Cabinet->Side)
	{
		const int32* Price = Tables.Prices.Find(Item);
		if (!Price || !WhyNotBuy(Cabinet->Side, *Price).IsEmpty() || !GetWorld()->GetAuthGameMode<AFlatlineGameMode>()->Spend(Cabinet->Side, *Price))
		{
			return;
		}
		Receive(FPackItem::Make(Item, SpecOf(Item).Stack)); // what does not fit lands on the ground: it has been paid for
		return;
	}
	Receive(FPackItem::Make(Item, SpecOf(Item).Stack));
}

void UPackComponent::DropStack(const FPackItem& Stack, FVector Offset)
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	// In front of the feet, but not through a wall.
	const FVector From = Me->GetPose().Feet + FVector(0, 0, 30);
	if (Offset.IsZero())
	{
		Offset = Me->GetActorForwardVector() * 60;
	}
	FVector To = From + Offset;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineDrop), false, Me);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
	{
		To = Hit.Location - Offset.GetSafeNormal() * 15;
	}
	if (GetWorld()->LineTraceSingleByChannel(Hit, To, To - FVector(0, 0, 500), ECC_Visibility, Params))
	{
		To = Hit.Location + FVector(0, 0, 5);
	}
	AItemPickup* Pickup = GetWorld()->SpawnActorDeferred<AItemPickup>(AItemPickup::StaticClass(), FTransform(To));
	Pickup->Stack = Stack;
	Pickup->FinishSpawning(FTransform(To));
}

void UPackComponent::ServerChooseRole_Implementation(uint8 NewRole)
{
#if !UE_BUILD_SHIPPING
	if (Content::GetMedicalTables()->Roles.IsValidIndex(NewRole) && CanHandleItems() && CastChecked<AFlatlineCharacter>(GetOwner())->CanChooseRole())
	{
		AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(CastChecked<AFlatlineCharacter>(GetOwner())->GetPlayerState());
		if (Player && !GetWorld()->GetAuthGameMode<AFlatlineGameMode>()->HasRoleSlot(*Player, NewRole))
		{
			return; // someone else was first
		}
		Role = NewRole;
		if (Player)
		{
			Player->Job = NewRole;
			Player->bJobChosen = true;
		}
		Restock();
	}
#endif
}
