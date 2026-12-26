#include "PackComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "Theatre.h"

using namespace Flatline;

namespace
{
	const Content::FItemSpec& SpecOf(FName Item) { return Content::GetMedicalTables()->Items.FindChecked(Item); }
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
	const FIntPoint Grid = Content::GetMedicalTables()->PackGrid;
	while (Count > 0)
	{
		FPackItem New;
		New.Item = Item;
		New.Count = FMath::Min(Count, Stack);
		bool bPlaced = false;
		for (const bool bTurned : { false, true })
		{
			for (int32 Cell = 0; Cell < Grid.X * Grid.Y && !bPlaced; ++Cell)
			{
				New.X = Cell % Grid.X;
				New.Y = Cell / Grid.X;
				New.bTurned = bTurned;
				bPlaced = Fits(Items, New);
			}
			if (bPlaced)
			{
				break;
			}
		}
		if (!bPlaced)
		{
			return Count;
		}
		Items.Add(New);
		Count -= New.Count;
	}
	return 0;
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
	}
	return Total;
}

// ---- Pickup ----

AItemPickup::AItemPickup()
{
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
	}
}

// ---- Component ----

UPackComponent::UPackComponent()
{
	SetIsReplicatedByDefault(true);
}

void UPackComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPackComponent, Items, COND_OwnerOnly);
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

int32 UPackComponent::GetTier() const
{
	return Content::GetMedicalTables()->Roles[Role].Tier;
}

void UPackComponent::Restock()
{
	Items.Reset();
	for (const TPair<FName, int32>& Entry : Content::GetMedicalTables()->Roles[Role].Kit)
	{
		FPackGrid::Add(Items, Entry.Key, Entry.Value);
	}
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

bool UPackComponent::IsAtCabinet() const
{
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Me->GetPose().Feet) < Content::GetMedicalTables()->CareReachCm)
		{
			return true;
		}
	}
	return false;
}

void UPackComponent::ServerTakeSupply_Implementation(FName Item)
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	if (CanHandleItems() && IsAtCabinet() && Content::GetMedicalTables()->Items.Contains(Item))
	{
		FPackGrid::Add(Items, Item, SpecOf(Item).Stack);
	}
}

void UPackComponent::ServerMove_Implementation(uint8 Index, int8 X, int8 Y, bool bTurned)
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	if (!Items.IsValidIndex(Index) || !CanHandleItems())
	{
		return;
	}
	FPackItem Moved = Items[Index];
	Moved.X = X;
	Moved.Y = Y;
	Moved.bTurned = bTurned;
	if (FPackGrid::Fits(Items, Moved, Index))
	{
		Items[Index] = Moved;
	}
}

void UPackComponent::ServerDrop_Implementation(uint8 Index)
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	if (!Items.IsValidIndex(Index) || !CanHandleItems())
	{
		return;
	}
	const AFlatlineCharacter* Me = CastChecked<AFlatlineCharacter>(GetOwner());
	// In front of the feet, but not through a wall.
	const FVector From = Me->GetPose().Feet + FVector(0, 0, 30);
	FVector To = From + Me->GetActorForwardVector() * 60;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineDrop), false, Me);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
	{
		To = Hit.Location - Me->GetActorForwardVector() * 15;
	}
	if (GetWorld()->LineTraceSingleByChannel(Hit, To, To - FVector(0, 0, 500), ECC_Visibility, Params))
	{
		To = Hit.Location + FVector(0, 0, 5);
	}
	AItemPickup* Pickup = GetWorld()->SpawnActorDeferred<AItemPickup>(AItemPickup::StaticClass(), FTransform(To));
	Pickup->Stack = Items[Index];
	Pickup->FinishSpawning(FTransform(To));
	Items.RemoveAt(Index);
}

void UPackComponent::ServerPickUp_Implementation(AItemPickup* Pickup)
{
	CastChecked<AFlatlineCharacter>(GetOwner())->GetHaul()->BreakFree();
	if (!CanReach(Pickup) || !CanHandleItems() || Pickup->IsActorBeingDestroyed())
	{
		return;
	}
	Pickup->Stack.Count = FPackGrid::Add(Items, Pickup->Stack.Item, Pickup->Stack.Count);
	if (Pickup->Stack.Count == 0)
	{
		Pickup->Destroy();
	}
}

void UPackComponent::ServerChooseRole_Implementation(uint8 NewRole)
{
#if !UE_BUILD_SHIPPING
	if (Content::GetMedicalTables()->Roles.IsValidIndex(NewRole) && CanHandleItems())
	{
		Role = NewRole;
		Restock();
	}
#endif
}
