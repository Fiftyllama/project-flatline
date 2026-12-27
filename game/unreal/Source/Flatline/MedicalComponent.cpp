#include "MedicalComponent.h"

#include "CareComponent.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "FlatlineMovement.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"

using namespace Flatline::Medical;

namespace
{
	constexpr double PublishInterval = 0.1;
}

const FPainTier& FOwnVitals::GetPainTier() const
{
	return Flatline::Content::GetMedicalTables()->Config.PainTierFor(Pain);
}

UMedicalComponent::UMedicalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UMedicalComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UMedicalComponent, Visible);
	DOREPLIFETIME_CONDITION(UMedicalComponent, Vitals, COND_OwnerOnly);
}

void UMedicalComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		ResetBody();
	}
}

void UMedicalComponent::ResetBody()
{
	const TSharedRef<const Flatline::Content::FMedicalTables> Tables = Flatline::Content::GetMedicalTables();
	// Every soldier has their own blood type; a scan reveals it.
	TArray<FName> Types;
	Tables->Config.BloodCompatibility.GetKeys(Types);
	Patient.Emplace(TSharedRef<const FMedicalConfig>(Tables, &Tables->Config), Types[FMath::RandHelper(Types.Num())]);
	Publish(true);
}

void UMedicalComponent::UseCurrentTables()
{
	if (Patient)
	{
		const TSharedRef<const Flatline::Content::FMedicalTables> Tables = Flatline::Content::GetMedicalTables();
		Patient->SetConfig(TSharedRef<const FMedicalConfig>(Tables, &Tables->Config));
		Publish(true);
	}
}

void UMedicalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Patient)
	{
		const AFlatlineCharacter* Character = CastChecked<AFlatlineCharacter>(GetOwner());
		Patient->bSprinting = Character->GetFlatlineMovement()->IsSprinting();
		Patient->bMoving = Character->GetVelocity().SizeSquared2D() > FMath::Square(30.f);
		Patient->bUnderActiveTreatment = Patient->bUnderKnife = false;
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			const FCareJob& Job = It->GetCare()->GetJob();
			Patient->bUnderActiveTreatment |= Job.Patient == Character;
			Patient->bUnderKnife |= Job.Patient == Character && UCareComponent::IsCutting(Job.Action);
		}
		Patient->Tick(DeltaTime);
		Publish(false);
	}
}

void UMedicalComponent::TakeHit(const FHit& Hit, bool bFromBehind)
{
	if (!Patient)
	{
		return;
	}
	if (Visible.bConscious)
	{
		Visible.bFellForward = bFromBehind; // only used if this hit puts the body down
	}
	FLimbState Severed;
	if (Patient->WouldSever(Hit) && Patient->RemoveLimb(Hit.Region, false, Severed))
	{
		CastChecked<AFlatlineCharacter>(GetOwner())->GetPack()->DropBeside(FOrganPart::FromLimb(Flatline::Content::GetMedicalTables()->LimbItem(Hit.Region), Severed), Hit.Region == ERegion::ArmR || Hit.Region == ERegion::LegR);
	}
	else
	{
		Patient->TakeHit(Hit);
	}
	Publish(true);
}

void UMedicalComponent::Treat(TFunctionRef<void(FPatient&)> Action)
{
	if (Patient)
	{
		Action(*Patient);
		Publish(true);
	}
}

void UMedicalComponent::Publish(bool bNow)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bChangedConsciousness = Visible.bConscious != Patient->IsConscious();
	if (!bNow && !bChangedConsciousness && Now < NextPublish)
	{
		return;
	}
	NextPublish = Now + PublishInterval;

	FVisibleBody Look;
	Look.bConscious = Patient->IsConscious();
	Look.bFellForward = Visible.bFellForward;
	for (const FWound& Wound : Patient->GetWounds())
	{
		(Wound.bDressed ? Look.Dressed : Look.Bleeding) |= 1 << static_cast<int32>(Wound.Region);
		Look.Arterial |= Wound.bArterial && !Wound.bPacked && !Wound.bDressed ? 1 << static_cast<int32>(Wound.Region) : 0;
	}
	for (const ERegion Limb : { ERegion::ArmL, ERegion::ArmR, ERegion::LegL, ERegion::LegR })
	{
		const uint8 Bit = 1 << static_cast<int32>(Limb);
		Look.Disabled |= Patient->GetLimbLoad(Limb) >= 1 ? Bit : 0;
		Look.Missing |= Patient->IsMissing(Limb) ? Bit : 0;
		Look.Splinted |= Patient->IsSplinted(Limb) ? Bit : 0;
		Look.Tourniquet |= Patient->HasTourniquet(Limb) ? Bit : 0;
	}
	Look.Bleeding &= ~Look.Tourniquet;
	Look.Arterial &= ~Look.Tourniquet;
	const FMedicalConfig& Config = Flatline::Content::GetMedicalTables()->Config;
	Visible = Look;

	const double Oxygen = Patient->GetOxygenDamage();
	Vitals.Condition = static_cast<uint8>(Patient->GetCondition());
	Vitals.OxygenBand = !Patient->IsConscious() ? 3 : Oxygen >= Config.OxyDelirium ? 2 : Oxygen >= Config.OxyBlur ? 1 : 0;
	Vitals.LegLoad = FMath::RoundToInt(100 * FMath::Max(Patient->GetLimbLoad(ERegion::LegL), Patient->GetLimbLoad(ERegion::LegR)));
	Vitals.Stamina = FMath::RoundToInt(Patient->GetStamina());
	Vitals.Arms = Patient->GetFunctionalArms();
	Vitals.bCrawlOnly = Patient->IsCrawlOnly();
	Vitals.bSedated = Patient->IsSedated();
	Vitals.bExhausted = Patient->IsExhausted();
	Vitals.Oxygen = FMath::RoundToInt(Oxygen);
	Vitals.BloodMl = FMath::RoundToInt(Patient->GetBloodMl());
	Vitals.BleedMlMin = static_cast<uint16>(FMath::Min(Patient->GetBleedMlMin(), 65535.0));
	Vitals.Pain = FMath::FloorToInt(Patient->GetPain());
	Vitals.WindowSec = FMath::CeilToInt(Patient->GetWindowRemainingSec());
}
