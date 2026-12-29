#include "Theatre.h"

#include "Brain.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"
#include "Art.h"

namespace
{
	const FVector TableSize(200, 80, 85);
	const FVector CabinetSize(50, 120, 190);

	UStaticMeshComponent* MakeBox(AActor& Actor)
	{
		Actor.SetRootComponent(Actor.CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
		UStaticMeshComponent* Mesh = Actor.CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
		Mesh->SetupAttachment(Actor.GetRootComponent());
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	}

	void ShapeBox(UStaticMeshComponent& Mesh, const FVector& Size, const FLinearColor& Color)
	{
		Mesh.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh.SetRelativeLocation(FVector(0, 0, Size.Z / 2));
		Mesh.SetRelativeScale3D(Size / 100);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), &Mesh);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Mesh.SetMaterial(0, Material);
	}
}

AOperatingTable::AOperatingTable()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1);
	Mesh = MakeBox(*this);
}

void AOperatingTable::BeginPlay()
{
	Super::BeginPlay();
	ShapeBox(*Mesh, TableSize, FLinearColor(0.12f, 0.3f, 0.28f));
	Flatline::Art::Dress(*Mesh, TEXT("operating_table"));
	Flatline::Art::Dress(*Mesh, TEXT("lamp"));
}

FVector AOperatingTable::GetHeadSpot() const
{
	return GetActorLocation() + GetActorRotation().RotateVector(FVector(-TableSize.X / 2 + 15, 0, TableSize.Z - 5));
}

AFlatlineCharacter* AOperatingTable::GetOccupant() const
{
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetHaul()->GetTable() == this)
		{
			return *It;
		}
	}
	return nullptr;
}

ASupplyCabinet::ASupplyCabinet()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1);
	Mesh = MakeBox(*this);
}

void ASupplyCabinet::BeginPlay()
{
	Super::BeginPlay();
	ShapeBox(*Mesh, CabinetSize, FLinearColor(0.7f, 0.68f, 0.6f));
	Flatline::Art::Dress(*Mesh, TEXT("supply_cabinet"));
}

void ASupplyCabinet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASupplyCabinet, Side);
}

// ---- Organ printer and body machine ----

AMachine::AMachine()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4);
	Mesh = MakeBox(*this);
}

void AMachine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMachine, Kind);
	DOREPLIFETIME(AMachine, Side);
	DOREPLIFETIME(AMachine, Making);
	DOREPLIFETIME(AMachine, DoneAt);
}

void AMachine::BeginPlay()
{
	Super::BeginPlay();
	ShapeBox(*Mesh, Kind == EMachine::Printer ? FVector(50, 100, 130) : FVector(60, 120, 230), Kind == EMachine::Printer ? FLinearColor(0.2f, 0.32f, 0.12f) : FLinearColor(0.12f, 0.16f, 0.34f));
	Flatline::Art::Dress(*Mesh, Kind == EMachine::Printer ? TEXT("organ_printer") : TEXT("body_machine"));
}

float AMachine::GetSecondsLeft() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return IsBusy() && State ? FMath::Max(0.0, DoneAt - State->GetServerWorldTimeSeconds()) : 0;
}

void AMachine::Start(FName Item)
{
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	Making = Item;
	DoneAt = GetWorld()->GetGameState()->GetServerWorldTimeSeconds() + (Kind == EMachine::Printer ? Tables.PrintSeconds : Tables.BodySeconds);
}

void AMachine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && IsBusy() && GetSecondsLeft() <= 0)
	{
		Finish();
		Making = NAME_None;
	}
}

void AMachine::Finish()
{
	const FVector Out = GetActorLocation() + GetActorForwardVector() * 95;
	if (Kind == EMachine::Printer)
	{
		FOrganPart Part;
		Part.Item = Making;
		FPackItem Stack;
		Stack.Item = Making;
		Stack.Count = 1;
		Stack.Parts = { Part };
		const FTransform At(Out + FVector(0, 0, 5));
		AItemPickup* Pickup = GetWorld()->SpawnActorDeferred<AItemPickup>(AItemPickup::StaticClass(), At);
		Pickup->Stack = Stack;
		Pickup->FinishSpawning(At);
		return;
	}
	// A whole body without a brain, lying in front of the machine.
	using namespace Flatline::Medical;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFlatlineCharacter* Body = GetWorld()->SpawnActor<AFlatlineCharacter>(Out + FVector(0, 0, 95), FRotator(0, GetActorRotation().Yaw + 90, 0), Params);
	Body->SetBodySide(Side);
	if (ABrainView* Newcomer = For.Get())
	{
		For = nullptr;
		for (TActorIterator<ABrainStorage> It(GetWorld()); It; ++It)
		{
			// Still there and still connected: walks out of the machine with a rifleman's kit.
			if (Newcomer->GetController() && It->Brains.RemoveAll([&](const FOrganPart& Brain) { return Brain.Mind == Newcomer; }) > 0)
			{
				Newcomer->Enter(*Body);
				return;
			}
		}
	}
	Body->GetPack()->Clear();
	Body->GetMedical()->Treat([](FPatient& Patient)
	{
		FOrganState None;
		Patient.Open(ERegion::Head);
		Patient.RemoveOrgan(EOrgan::Brain, None);
		Patient.Close(ERegion::Head);
		Patient.bPreserved = true;
	});
}
