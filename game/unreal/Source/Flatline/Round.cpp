#include "Round.h"

#include "Device.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Flatline.h"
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

AFlatlinePlayerState::AFlatlinePlayerState()
{
	Operator = CreateDefaultSubobject<UOperatorComponent>(TEXT("Operator"));
}

void AFlatlinePlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFlatlinePlayerState, Side);
	DOREPLIFETIME(AFlatlinePlayerState, Job);
	DOREPLIFETIME(AFlatlinePlayerState, bJobChosen);
	DOREPLIFETIME(AFlatlinePlayerState, Squad);
	DOREPLIFETIME(AFlatlinePlayerState, bActing);
	DOREPLIFETIME_CONDITION(AFlatlinePlayerState, RolesOpen, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AFlatlinePlayerState, bCanStandIn, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AFlatlinePlayerState, Pool, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AFlatlinePlayerState, IncomePerMin, COND_OwnerOnly);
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

AZone::AZone()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Disc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Disc"));
	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	for (UStaticMeshComponent* Mesh : { Disc.Get(), Pole.Get() })
	{
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AZone, Side);
}

void AZone::BeginPlay()
{
	Super::BeginPlay();
	const double Radius = GetRadius();
	Disc->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Disc->SetRelativeScale3D(FVector(Radius / 50, Radius / 50, 0.02));
	Pole->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Pole->SetRelativeLocation(FVector(0, 0, 400));
	Pole->SetRelativeScale3D(FVector(0.15, 0.15, 8)); // seen over cover from across the map
	Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
	Disc->SetMaterial(0, Paint);
	Pole->SetMaterial(0, Paint);
	OnRep_Side();
}

void AZone::OnRep_Side()
{
	if (Paint)
	{
		Paint->SetVectorParameterValue(TEXT("Color"), Side ? SideColor(Side) * 1.6f : FLinearColor(0.5f, 0.5f, 0.5f));
	}
}

bool AZone::Contains(const FVector& Feet) const
{
	const FVector Offset = Feet - GetActorLocation();
	return Offset.SizeSquared2D() < FMath::Square(GetRadius()) && FMath::Abs(Offset.Z) < 300;
}

double ABaseZone::GetRadius() const
{
	return Content::GetMedicalTables()->ZoneRadiusCm;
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

// ---- Resource points ----

void FPointRules::Step(double Dt, double CaptureSeconds, const int32 (&Present)[2])
{
	bContested = Present[0] > 0 && Present[1] > 0;
	if (bContested)
	{
		return;
	}
	const uint8 Here = Present[0] > 0 ? 1 : Present[1] > 0 ? 2 : 0;
	if (Here && Here != Side && (Held <= 0 || Taker == Here))
	{
		Taker = Here;
		Held += Dt;
		if (Held >= CaptureSeconds)
		{
			Side = Here;
			Taker = 0;
			Held = 0;
		}
		return;
	}
	Held = FMath::Max(0.0, Held - Dt);
	Taker = Held > 0 ? Taker : 0;
}

void AResourcePoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AResourcePoint, Label);
	DOREPLIFETIME(AResourcePoint, Taker);
	DOREPLIFETIME(AResourcePoint, Held);
	DOREPLIFETIME(AResourcePoint, bContested);
}

double AResourcePoint::GetRadius() const
{
	return Content::GetMedicalTables()->PointRadiusCm;
}

void AResourcePoint::Step(double Dt, const int32 (&Present)[2])
{
	Rules.Step(Dt, Content::GetMedicalTables()->PointSeconds, Present);
	if (Side != Rules.Side)
	{
		Side = Rules.Side;
		OnRep_Side();
		UE_LOG(LogFlatline, Log, TEXT("ROUND point %s to side %d"), *Label, Side);
	}
	Taker = Rules.Taker;
	Held = FMath::Clamp(FMath::FloorToInt(Rules.Held), 0, 255);
	bContested = Rules.bContested;
}

void AResourcePoint::Reset()
{
	Rules = FPointRules();
	const int32 Nobody[2] = {};
	Step(0, Nobody);
}

FLinearColor Flatline::SideColor(uint8 Side)
{
	return Side == 1 ? FLinearColor(0.045f, 0.09f, 0.2f) : Side == 2 ? FLinearColor(0.34f, 0.2f, 0.035f) : FLinearColor(0.19f, 0.18f, 0.11f);
}

FString Flatline::SideName(uint8 Side)
{
	return Side == 1 || Side == 2 ? Content::GetMedicalTables()->Sides[Side - 1] : FString(TEXT("Nobody"));
}
