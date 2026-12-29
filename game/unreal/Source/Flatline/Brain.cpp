#include "Brain.h"

#include "Components/InputComponent.h"
#include "Device.h"
#include "Art.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "Round.h"

using namespace Flatline;
using namespace Flatline::Medical;

ABrainView::ABrainView()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ABrainView::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABrainView, Holder);
	DOREPLIFETIME(ABrainView, Watching);
	DOREPLIFETIME(ABrainView, Place);
	DOREPLIFETIME(ABrainView, bCooled);
	DOREPLIFETIME(ABrainView, Damage);
	DOREPLIFETIME(ABrainView, bNewcomer);
}

FOrganPart ABrainView::Extract(AFlatlineCharacter& Body, float Damage)
{
	FOrganPart Part;
	Part.Item = TEXT("brain");
	Part.Damage = Damage;
	APlayerController* Player = Cast<APlayerController>(Body.GetController());
	if (Player || Body.IsAbsent())
	{
		Part.Whose = !Player ? Body.GetAbsentName() : Player->PlayerState ? Player->PlayerState->GetPlayerName() : FString();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABrainView* View = Body.GetWorld()->SpawnActor<ABrainView>(Body.GetActorLocation(), FRotator::ZeroRotator, Params);
		View->Home = &Body;
		View->Damage = Damage;
		View->NextLocate = Body.GetWorld()->GetTimeSeconds() + 0.25; // the item is about to be put somewhere
		Part.Mind = View;
		if (Player)
		{
			Player->Possess(View);
		}
		else
		{
			// Whoever returns, returns to their brain.
			View->AbsentName = Body.GetAbsentName();
			View->AbsentToken = Body.AbsentToken;
			View->AbsentSquad = Body.GetAbsentSquad();
			Body.SetAbsent(FString(), FString(), 0);
		}
	}
	UE_LOG(LogFlatline, Log, TEXT("BRAIN out of %s player=%d"), *Body.GetName(), Player != nullptr);
	return Part;
}

void ABrainView::Enter(AFlatlineCharacter& Body)
{
	if (AController* Player = GetController(); Player && !Body.GetController())
	{
		UE_LOG(LogFlatline, Log, TEXT("BRAIN into %s"), *Body.GetName());
		Player->Possess(&Body);
		Destroy();
	}
	else if (!AbsentToken.IsEmpty() && !Body.GetController() && !Body.IsAbsent())
	{
		Body.SetAbsent(AbsentName, AbsentToken, AbsentSquad);
		Destroy();
	}
}

void ABrainView::Join(APlayerController& Player, ABrainStorage& Storage)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABrainView* View = Player.GetWorld()->SpawnActor<ABrainView>(Storage.GetActorLocation() + FVector(0, 0, 130), FRotator::ZeroRotator, Params);
	View->bNewcomer = true;
	FOrganPart Part;
	Part.Item = TEXT("brain");
	Part.Whose = Player.PlayerState ? Player.PlayerState->GetPlayerName() : FString();
	Part.Mind = View;
	Storage.Brains.Add(Part);
	Player.Possess(View);
}

void ABrainView::Locate()
{
	Holder = nullptr;
	Place = EBrainPlace::Lost;
	bCooled = false;
	auto Look = [this](const TArray<FOrganPart>& Parts, AActor* Where, EBrainPlace What, bool bCold)
	{
		for (const FOrganPart& Part : Parts)
		{
			if (Part.Mind == this)
			{
				Holder = Where;
				Place = What;
				bCooled = bCold;
				Damage = Part.Damage;
			}
		}
	};
	auto Cools = [](const FPackItem& Item) { return Content::GetMedicalTables()->Items.FindChecked(Item.Item).Cools > 0; };
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		for (const FPackItem& Item : It->GetPack()->GetItems())
		{
			Look(Item.Parts, *It, EBrainPlace::Carried, Cools(Item));
		}
	}
	for (TActorIterator<AItemPickup> It(GetWorld()); It; ++It)
	{
		if (!It->IsActorBeingDestroyed())
		{
			Look(It->Stack.Parts, *It, EBrainPlace::Ground, !It->Stack.Parts.IsEmpty() && Cools(It->Stack));
		}
	}
	for (TActorIterator<ABrainStorage> It(GetWorld()); It; ++It)
	{
		Look(It->Brains, *It, EBrainPlace::Storage, false);
	}
	const AFlatlineCharacter* Soldier = Cast<AFlatlineCharacter>(Chosen);
	if (!IsValid(Soldier) || !Soldier->GetMedical()->IsConscious())
	{
		Chosen = nullptr;
	}
	Watching = Chosen ? Chosen : Holder;
}

void ABrainView::ServerNext_Implementation()
{
	TArray<AActor*> All = { nullptr };
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetMedical()->IsConscious() && *It != Holder && It->GetSide() == AFlatlinePlayerState::SideOf(GetPlayerState()))
		{
			All.Add(*It);
		}
	}
	Chosen = All[(All.IndexOfByKey(Chosen.Get()) + 1) % All.Num()];
	NextLocate = 0;
}

void ABrainView::ServerNewBody_Implementation()
{
#if !UE_BUILD_SHIPPING
	AController* Player = GetController();
	if (const AFlatlineGameState* State = GetWorld()->GetGameState<AFlatlineGameState>(); State && State->bBegan)
	{
		return;
	}
	if (IsValid(Home) && !Home->GetController())
	{
		Home->ResetSoldier();
		Enter(*Home);
	}
	else if (Player)
	{
		Player->UnPossess();
		GetWorld()->GetAuthGameMode()->RestartPlayer(Player);
		Destroy();
	}
#endif
}

FVector ABrainView::GetFocus() const
{
	if (!IsValid(Watching))
	{
		return GetActorLocation();
	}
	const AFlatlineCharacter* Soldier = Cast<AFlatlineCharacter>(Watching);
	return Soldier ? Soldier->GetEyeLocation() : Watching->GetActorLocation() + FVector(0, 0, Watching->IsA<ABrainStorage>() ? 130 : 25);
}

void ABrainView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && GetWorld()->GetTimeSeconds() >= NextLocate)
	{
		NextLocate = GetWorld()->GetTimeSeconds() + 0.25;
		Locate();
	}
	SetActorLocation(GetFocus()); // on the server too: it decides what this player is sent
}

void ABrainView::Orbit(const UWorld& World, const AActor* Subject, const FVector& Focus, const FRotator& View, FMinimalViewInfo& Out)
{
	FVector From = Focus - View.Vector() * 260;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineSpectate), false, Subject);
	if (World.SweepSingleByChannel(Hit, Focus, From, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12), Params))
	{
		From = Hit.Location;
	}
	Out.Location = From;
	Out.Rotation = View;
	Out.FOV = 90;
}

void ABrainView::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Orbit(*GetWorld(), Watching, GetFocus(), GetControlRotation(), OutResult);
}

void ABrainView::LookX(float Value)
{
	if (UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState()); Remote && Remote->GetUsing())
	{
		Remote->Look(FVector2D(Value * 2, 0));
		return;
	}
	if (Controller && Value != 0)
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw += Value * 2;
		Controller->SetControlRotation(View);
	}
}

void ABrainView::LookY(float Value)
{
	if (UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState()); Remote && Remote->GetUsing())
	{
		Remote->Look(FVector2D(0, Value * 2));
		return;
	}
	if (Controller && Value != 0)
	{
		FRotator View = Controller->GetControlRotation();
		View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + Value * 2, -80.0, 80.0);
		Controller->SetControlRotation(View);
	}
}

void ABrainView::Press()
{
	UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState());
	if (Remote && Remote->GetUsing()) Remote->SetTrigger(true);
	else ServerNext();
}

void ABrainView::Unpress()
{
	if (UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState())) Remote->SetTrigger(false);
}

void ABrainView::NextDevice()
{
	if (UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState())) Remote->ServerNext();
}

void ABrainView::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindAxisKey(EKeys::MouseX, this, &ABrainView::LookX);
	Input->BindAxisKey(EKeys::MouseY, this, &ABrainView::LookY);
	Input->BindAxisKey(EKeys::Gamepad_RightX, this, &ABrainView::LookX);
	Input->BindAxisKey(EKeys::Gamepad_RightY, this, &ABrainView::LookY);
	for (const FKey& Key : { EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger })
	{
		Input->BindKey(Key, IE_Pressed, this, &ABrainView::Press);
		Input->BindKey(Key, IE_Released, this, &ABrainView::Unpress);
	}
	Input->BindKey(EKeys::T, IE_Pressed, this, &ABrainView::NextDevice);
	Input->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &ABrainView::NextDevice);
	Input->BindKey(EKeys::F5, IE_Pressed, this, &ABrainView::ServerNewBody);
}

// ---- Storage ----

ABrainStorage::ABrainStorage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(5);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCanEverAffectNavigation(false);
}

void ABrainStorage::BeginPlay()
{
	Super::BeginPlay();
	const FVector Size(60, 140, 160);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Mesh->SetRelativeLocation(FVector(0, 0, Size.Z / 2));
	Mesh->SetRelativeScale3D(Size / 100);
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
	Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.35f, 0.16f, 0.22f));
	Mesh->SetMaterial(0, Material);
	Flatline::Art::Dress(*Mesh, TEXT("brain_storage"));
}

void ABrainStorage::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABrainStorage, Brains);
}

ABrainStorage* ABrainStorage::Find(const UWorld& World, uint8 Side)
{
	const ABaseZone* Base = ABaseZone::Find(World, Side);
	ABrainStorage* Best = nullptr;
	for (TActorIterator<ABrainStorage> It(&World); It; ++It)
	{
		if (Base && (!Best || It->GetDistanceTo(Base) < Best->GetDistanceTo(Base))) Best = *It;
	}
	return Best;
}

void ABrainStorage::Repair(FOrganPart& Brain, double Seconds)
{
	Brain.Damage = FMath::Max(0.0, Brain.Damage - Content::GetMedicalTables()->Config.BrainRepairPerMin * Seconds / 60);
}

bool ABrainStorage::IsReady(const FOrganPart& Brain)
{
	return Brain.Damage < Content::GetMedicalTables()->Config.Organs[static_cast<int32>(EOrgan::Brain)].DamagedAt;
}

void ABrainStorage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		for (FOrganPart& Brain : Brains)
		{
			Repair(Brain, DeltaSeconds);
		}
	}
}
