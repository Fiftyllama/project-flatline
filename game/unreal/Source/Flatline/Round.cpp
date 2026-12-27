#include "Round.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"

using namespace Flatline;

void FRoundRules::Step(double Dt, double HoldSeconds, const int32 (&Attackers)[2], const int32 (&Defenders)[2], const int32 (&Conscious)[2])
{
	bBegan |= Conscious[0] > 0 && Conscious[1] > 0;
	if (!bBegan || Winner)
	{
		return;
	}
	for (int32 i = 0; i < 2; ++i)
	{
		bContested[i] = Attackers[i] > 0 && Defenders[i] > 0;
		if (!bContested[i])
		{
			Held[i] = FMath::Max(0.0, Held[i] + (Attackers[i] > 0 ? Dt : -Dt));
		}
		if (Held[i] >= HoldSeconds && !Winner)
		{
			Winner = i == 0 ? 2 : 1;
			Why = ERoundEnd::BaseTaken;
		}
	}
	if (!Winner && (Conscious[0] == 0 || Conscious[1] == 0))
	{
		Winner = Conscious[0] > 0 ? 1 : Conscious[1] > 0 ? 2 : 3;
		Why = ERoundEnd::Collapse;
	}
}

void AFlatlinePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFlatlinePlayerState, Side);
}

uint8 AFlatlinePlayerState::SideOf(const APlayerState* Player)
{
	const AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Player);
	return Mine ? Mine->Side : 0;
}

void AFlatlineGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFlatlineGameState, bRound);
	DOREPLIFETIME(AFlatlineGameState, bBegan);
	DOREPLIFETIME(AFlatlineGameState, Held);
	DOREPLIFETIME(AFlatlineGameState, Contested);
	DOREPLIFETIME(AFlatlineGameState, Winner);
	DOREPLIFETIME(AFlatlineGameState, Why);
	DOREPLIFETIME(AFlatlineGameState, RestartIn);
}

ABaseZone::ABaseZone()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Disc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Disc"));
	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	for (UStaticMeshComponent* Mesh : { Disc.Get(), Pole.Get() })
	{
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ABaseZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABaseZone, Side);
}

void ABaseZone::BeginPlay()
{
	Super::BeginPlay();
	const double Radius = Content::GetMedicalTables()->ZoneRadiusCm;
	Disc->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Disc->SetRelativeScale3D(FVector(Radius / 50, Radius / 50, 0.02));
	Pole->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Pole->SetRelativeLocation(FVector(0, 0, 400));
	Pole->SetRelativeScale3D(FVector(0.15, 0.15, 8)); // seen over cover from across the map
	for (UStaticMeshComponent* Mesh : { Disc.Get(), Pole.Get() })
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
		Material->SetVectorParameterValue(TEXT("Color"), SideColor(Side) * 1.6f);
		Mesh->SetMaterial(0, Material);
	}
}

bool ABaseZone::Contains(const FVector& Feet) const
{
	const FVector Offset = Feet - GetActorLocation();
	return Offset.SizeSquared2D() < FMath::Square(Content::GetMedicalTables()->ZoneRadiusCm) && FMath::Abs(Offset.Z) < 300;
}

ABaseZone* ABaseZone::Find(const UWorld& World, uint8 Side)
{
	for (TActorIterator<ABaseZone> It(&World); It; ++It)
	{
		if (It->Side == Side)
		{
			return *It;
		}
	}
	return nullptr;
}

FLinearColor Flatline::SideColor(uint8 Side)
{
	return Side == 1 ? FLinearColor(0.045f, 0.09f, 0.2f) : Side == 2 ? FLinearColor(0.34f, 0.2f, 0.035f) : FLinearColor(0.19f, 0.18f, 0.11f);
}

FString Flatline::SideName(uint8 Side)
{
	return Side == 1 || Side == 2 ? Content::GetMedicalTables()->Sides[Side - 1] : FString(TEXT("Nobody"));
}
