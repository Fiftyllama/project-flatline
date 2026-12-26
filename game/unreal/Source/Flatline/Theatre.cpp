#include "Theatre.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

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
}
