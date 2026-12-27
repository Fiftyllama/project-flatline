#include "Patient.h"

namespace Flatline::Medical
{
	namespace
	{
		constexpr double MaxStepSec = 0.25;
		constexpr double MaxChannel = 400;      // display ceiling for damage channels (section 3)
		constexpr double MaxOrganDamage = 200;
		constexpr double MaxStamina = 100;
		constexpr double RecoveredStamina = 20; // exhaustion ends here

		bool IsLimb(ERegion Region)
		{
			return Region == ERegion::ArmL || Region == ERegion::ArmR || Region == ERegion::LegL || Region == ERegion::LegR;
		}
	}

	FPatient::FPatient(TSharedRef<const FMedicalConfig> InConfig, FName InBloodType)
		: Config(MoveTemp(InConfig))
		, BloodType(InBloodType)
		, BloodMl(Config->BloodVolumeMl)
	{
	}

	// ---- Time ----

	void FPatient::Tick(double DeltaSeconds)
	{
		while (DeltaSeconds > 0 && Vital != EVitalState::UnviableBody && !bPreserved)
		{
			const double Dt = FMath::Min(DeltaSeconds, MaxStepSec);
			Step(Dt);
			DeltaSeconds -= Dt;
		}
	}

	void FPatient::Step(double Dt)
	{
		StepTourniquets(Dt);
		StepFractures(Dt);
		StepDrugs(Dt);
		for (FWound& Wound : Wounds)
		{
			Wound.TreatedSec += Wound.bDressed ? Dt : 0;
		}
		BloodMl = FMath::Max(0.0, BloodMl - GetBleedMlMin() * Dt / 60.0);
		StepOxygen(Dt);

		// A patient who arrests during this step starts with a full window.
		const bool bWasArrested = Vital == EVitalState::Arrest;
		StepToxin(Dt);
		if (bWasArrested)
		{
			WindowRemainingSec -= Dt * (bUnderActiveTreatment ? Config->WindowTreatedFactor : 1.0);
			if (WindowRemainingSec <= 0)
			{
				WindowRemainingSec = 0;
				Vital = EVitalState::UnviableBody;
			}
		}
		ArrestIfOxygenFailed();
		StepPain(Dt);
	}

	void FPatient::StepDrugs(double Dt)
	{
		if (Vital != EVitalState::Circulating)
		{
			return; // nothing moves without a pulse
		}
		const double Minutes = Dt / 60.0;
		double Purge = 0;
		FName Purger;
		for (const auto& Entry : Drugs)
		{
			const FDrugRules* Drug = Config->Drugs.Find(Entry.Key);
			if (Drug && Drug->PurgePerMin > Purge)
			{
				Purge = Drug->PurgePerMin;
				Purger = Entry.Key;
			}
		}
		for (auto It = Drugs.CreateIterator(); It; ++It)
		{
			const FDrugRules* Drug = Config->Drugs.Find(It.Key());
			if (!Drug)
			{
				It.RemoveCurrent();
				continue;
			}
			const EDose Dose = GetDose(It.Key());
			AddToxin((Drug->ToxPerMin + (Dose == EDose::Critical ? Drug->CriticalToxPerMin : Dose == EDose::Overdose ? Drug->OverdoseToxPerMin : 0.0)) * Minutes);
			OxygenDamage = FMath::Clamp(OxygenDamage + Drug->OxyPerSec * Dt, 0.0, Config->OxyArrest);
			It.Value() -= (Drug->WearsOffPerMin + (It.Key() == Purger ? 0.0 : Purge)) * Minutes;
			if (It.Value() <= 0)
			{
				It.RemoveCurrent();
			}
		}
	}

	EDose FPatient::GetDose(FName Name) const
	{
		const FDrugRules* Drug = Config->Drugs.Find(Name);
		const double Units = Drugs.FindRef(Name);
		return !Drug ? EDose::Safe : Units > Drug->CriticalAt ? EDose::Critical : Units > Drug->OverdoseAt ? EDose::Overdose : EDose::Safe;
	}

	double FPatient::GetPainRelief() const
	{
		double Best = 0;
		for (const auto& Entry : Drugs)
		{
			if (const FDrugRules* Drug = Config->Drugs.Find(Entry.Key))
			{
				Best = FMath::Max(Best, Drug->PainRelief * (GetDose(Entry.Key) == EDose::Safe ? 1 : 2)); // an overdose doubles it (section 7)
			}
		}
		return Best;
	}

	bool FPatient::IsSedated() const
	{
		for (const auto& Entry : Drugs)
		{
			const FDrugRules* Drug = Config->Drugs.Find(Entry.Key);
			if (Drug && Drug->SedatesAt > 0 && Entry.Value >= Drug->SedatesAt)
			{
				return true;
			}
		}
		return false;
	}

	double FPatient::GetFlinchChance() const
	{
		return IsConscious() ? Config->SurgeryFlinchChance * FMath::Clamp(1.0 - GetPainRelief() / Config->SurgeryReliefNeeded, 0.0, 1.0) : 0.0;
	}

	void FPatient::StepFractures(double Dt)
	{
		for (const ERegion Leg : { ERegion::LegL, ERegion::LegR })
		{
			FRegionState& Region = Regions[static_cast<int32>(Leg)];
			if (bMoving && IsConscious() && Region.bFractured && !Region.bSplinted)
			{
				Region.Brute = FMath::Max(Region.Brute, FMath::Min(MaxChannel, Region.Brute + Config->FractureWalkDamagePerSec * Dt));
			}
		}
	}

	double FPatient::GetPainSource() const
	{
		// The worst source counts in full and the rest only in part, so many small wounds do not add up to agony.
		double Worst = 0;
		double Sum = 0;
		auto Add = [&](double Source) { Worst = FMath::Max(Worst, Source); Sum += Source; };
		Add(Toxin * Config->PainPerToxin);
		Add(bUnderKnife ? Config->SurgeryPain : 0.0);
		for (const FWound& Wound : Wounds)
		{
			const double Settled = FMath::Clamp(Wound.TreatedSec / Config->PainSettleSec, 0.0, 1.0);
			const double Left = Wound.bDressed ? FMath::Lerp(Config->PainDressedFactor, Config->PainSettledFactor, Settled) : 1.0;
			Add(Wound.Damage * (Wound.Type == EDamageType::Burn ? Config->PainPerBurn : Config->PainPerBrute) * Left);
		}
		for (int32 i = 0; i < NumRegions; ++i)
		{
			const FRegionState& Region = Regions[i];
			Add(GetOldDamage(static_cast<ERegion>(i)) * Config->PainPerBrute * Config->PainSettledFactor);
			Add(Region.bFractured ? Config->PainFracture * (Region.bSplinted ? Config->PainSplintedFactor : 1.0) : 0.0);
			Add(Region.bOpen ? Config->IncisionPain : 0.0);
		}
		const double Total = Worst + Config->PainOtherShare * (Sum - Worst);
		return FMath::Max(0.0, FMath::Min(Total, 100.0) - GetPainRelief());
	}

	void FPatient::StepPain(double Dt)
	{
		const double Source = GetPainSource();
		Pain = Source > Pain ? FMath::Min(Source, Pain + Config->PainRisePerSec * Dt) : FMath::Max(Source, Pain - Config->PainFallPerSec * Dt);
	}

	void FPatient::StepTourniquets(double Dt)
	{
		for (FRegionState& Region : Regions)
		{
			if (!Region.bTourniquet || Region.bMissing) // nothing below a stump to starve
			{
				continue;
			}
			Region.TourniquetSec += Dt;
			const double HarmfulSec = FMath::Clamp(Region.TourniquetSec - Config->TourniquetDelaySec, 0.0, Dt);
			const double Before = Region.Brute;
			Region.Brute = FMath::Max(Before, FMath::Min(MaxChannel, Before + HarmfulSec * Config->TourniquetDamagePerSec));
			Region.TourniquetDamage += Region.Brute - Before;
		}
	}

	void FPatient::StepOxygen(double Dt)
	{
		double Net = GetOxygenBalance();
		if (bSprinting)
		{
			Stamina = FMath::Max(0.0, Stamina - Config->StaminaCostPerSec * Dt);
			bExhausted |= Stamina <= 0;
		}
		else if (Net > 0 && Stamina < MaxStamina && IsConscious())
		{
			// Up to half the surplus refills stamina; the rest heals OXY.
			const double Spent = FMath::Min(Net * 0.5 * Dt, (MaxStamina - Stamina) / Config->StaminaPerOxy);
			Stamina = FMath::Min(MaxStamina, Stamina + Spent * Config->StaminaPerOxy);
			Net -= Spent / Dt;
			if (Stamina >= RecoveredStamina)
			{
				bExhausted = false;
			}
		}

		OxygenDamage = FMath::Clamp(OxygenDamage - Net * Dt, 0.0, Config->OxyArrest);
		if (Net < 0 && BloodMl <= Config->BloodVolumeMl * Config->CriticalBloodFraction)
		{
			OxygenDamage = FMath::Max(OxygenDamage, Config->OxyBlackout);
		}
	}

	void FPatient::StepToxin(double Dt)
	{
		const double Minutes = Dt / 60.0;
		const double Before = Toxin;
		const FOrganState& Liver = GetOrgan(EOrgan::Liver);

		double RatePerMin = -Config->LiverFilterPerMin;
		if (Liver.bDestroyed)
		{
			RatePerMin = Config->LiverDestroyedToxPerMin;
		}
		else if (IsOrganImpaired(EOrgan::Liver))
		{
			RatePerMin = 0;
		}
		Toxin = FMath::Clamp(Before + RatePerMin * Minutes, 0.0, MaxChannel);

		if (Before > 0)
		{
			for (int32 i = 0; i < NumOrgans; ++i)
			{
				DamageOrgan(static_cast<EOrgan>(i), Config->Organs[i].ToxDamagePerMin * Minutes * Before / 100.0);
			}
		}
	}

	// ---- Harm ----

	void FPatient::TakeHit(const FHit& Hit)
	{
		// Physical damage is recorded in every state: an unviable body can still be shot.
		FRegionState& Region = Regions[static_cast<int32>(Hit.Region)];
		(Hit.Type == EDamageType::Brute ? Region.Brute : Region.Burn) += Hit.Damage;

		if (Hit.bBone)
		{
			DamageBone(Hit.Region, Hit.Damage);
		}

		FWound& Wound = Wounds.AddDefaulted_GetRef();
		Wound.Region = Hit.Region;
		Wound.Type = Hit.Type;
		Wound.Tier = TierForDamage(Hit.Damage);
		Wound.Damage = Hit.Damage;
		if (Hit.Profile)
		{
			Wound.FlowMlMin = Hit.Profile->FlowMlMin;
			Wound.bNeedsPacking = Hit.Profile->bDeep;
		}
		else
		{
			Wound.FlowMlMin = Hit.Damage * Config->BleedPerDamageMlMin * (Hit.Type == EDamageType::Burn ? Config->BurnBleedFactor : 1.0);
			Wound.bNeedsPacking = Hit.Type == EDamageType::Brute && Hit.Damage >= Config->PackingThreshold;
		}
		if (Hit.bArtery)
		{
			Wound.bArterial = Wound.bNeedsPacking = true;
			Wound.FlowMlMin += Config->ArteryFlowMlMin;
		}

		if (!Hit.Organ)
		{
			return;
		}
		const EOrgan Organ = *Hit.Organ;
		const FOrganRules& OrganRules = Rules(Organ);
		double Amount = Hit.Damage;
		if (Hit.Profile)
		{
			Amount = OrganRules.ProfileHits > 0 ? OrganRules.DestroyedAt / OrganRules.ProfileHits : Hit.Profile->Internal;
			if (Hit.Profile->bCritical && Organ == EOrgan::Brain)
			{
				Amount = OrganRules.DestroyedAt;
			}
		}
		DamageOrgan(Organ, Amount);
		if (Hit.Profile && Hit.Profile->bCritical && Organ == EOrgan::Heart)
		{
			Arrest();
		}
	}

	void FPatient::DamageBone(ERegion Limb, double Amount)
	{
		// Deterministic, so a broken bone always has a cause the player can point at.
		FRegionState& Region = Regions[static_cast<int32>(Limb)];
		Region.BoneDamage += Amount;
		if (IsLimb(Limb) && !Region.bMissing && !Region.bFractured && Region.BoneDamage >= Config->BoneBreaksAt)
		{
			Region.bFractured = true;
			Region.bSplinted = false;
		}
	}

	void FPatient::AddToxin(double Amount)
	{
		if (Vital != EVitalState::UnviableBody)
		{
			Toxin = FMath::Clamp(Toxin + Amount, 0.0, MaxChannel);
		}
	}

	void FPatient::AddOxygenDamage(double Amount)
	{
		if (Vital != EVitalState::UnviableBody)
		{
			OxygenDamage = FMath::Clamp(OxygenDamage + Amount, 0.0, Config->OxyArrest);
			ArrestIfOxygenFailed();
		}
	}

	void FPatient::DamageOrgan(EOrgan Organ, double Amount)
	{
		FOrganState& State = Organs[static_cast<int32>(Organ)];
		if (State.bMissing)
		{
			return;
		}
		State.Damage = FMath::Clamp(State.Damage + Amount, 0.0, MaxOrganDamage);
		if (!State.bDestroyed && State.Damage >= Rules(Organ).DestroyedAt)
		{
			State.bDestroyed = true;
			// Losing either half of the vital pair stops both (sections 2.5 and 3).
			if (Organ == EOrgan::Brain || Organ == EOrgan::Heart)
			{
				Arrest();
			}
		}
	}

	void FPatient::Arrest()
	{
		if (Vital == EVitalState::Circulating)
		{
			Vital = EVitalState::Arrest;
			WindowRemainingSec = Config->WindowSec;
			bCprUsed = false;
		}
	}

	void FPatient::ArrestIfOxygenFailed()
	{
		if (OxygenDamage >= Config->OxyArrest)
		{
			Arrest();
		}
	}

	// ---- Care ----

	bool FPatient::PackWound(int32 Index)
	{
		if (!Wounds.IsValidIndex(Index))
		{
			return false;
		}
		FWound& Wound = Wounds[Index];
		if (Wound.bDressed || Wound.bPacked || !Wound.bNeedsPacking)
		{
			return false;
		}
		Wound.bPacked = true;
		return true;
	}

	bool FPatient::DressWound(int32 Index)
	{
		if (!Wounds.IsValidIndex(Index))
		{
			return false;
		}
		FWound& Wound = Wounds[Index];
		if (Wound.bDressed || Wound.bArterial || (Wound.bNeedsPacking && !Wound.bPacked))
		{
			return false;
		}
		Wound.bDressed = true;
		return true;
	}

	bool FPatient::SutureWound(int32 Index)
	{
		if (!Wounds.IsValidIndex(Index) || !Wounds[Index].bArterial || Wounds[Index].bDressed)
		{
			return false;
		}
		Wounds[Index].bDressed = true; // closed and covered
		return true;
	}

	bool FPatient::DressWorst(TOptional<ERegion> Region)
	{
		int32 Worst = INDEX_NONE;
		for (int32 i = 0; i < Wounds.Num(); ++i)
		{
			const FWound& Wound = Wounds[i];
			const bool bCanDress = !Wound.bDressed && !Wound.bArterial && (!Wound.bNeedsPacking || Wound.bPacked);
			if (!bCanDress || (Region && Wound.Region != *Region))
			{
				continue;
			}
			if (Worst == INDEX_NONE || Wound.FlowMlMin > Wounds[Worst].FlowMlMin)
			{
				Worst = i;
			}
		}
		return DressWound(Worst);
	}

	void FPatient::SetTourniquet(ERegion Limb, bool bApplied)
	{
		FRegionState& Region = Regions[static_cast<int32>(Limb)];
		if (IsLimb(Limb) && Region.bTourniquet != bApplied)
		{
			Region.bTourniquet = bApplied;
			Region.TourniquetSec = 0;
		}
	}

	bool FPatient::Splint(ERegion Limb)
	{
		FRegionState& Region = Regions[static_cast<int32>(Limb)];
		if (!Region.bFractured || Region.bSplinted)
		{
			return false;
		}
		Region.bSplinted = true;
		return true;
	}

	bool FPatient::SetFracture(ERegion Limb)
	{
		FRegionState& Region = Regions[static_cast<int32>(Limb)];
		if (!Region.bFractured)
		{
			return false;
		}
		Region.bFractured = Region.bSplinted = false;
		Region.BoneDamage = 0;
		return true;
	}

	void FPatient::GiveDrug(FName Drug, double Units)
	{
		if (Vital != EVitalState::UnviableBody && Units > 0 && Config->Drugs.Contains(Drug))
		{
			Drugs.FindOrAdd(Drug) += Units;
		}
	}

	ERegion FPatient::RegionOf(EOrgan Organ)
	{
		return Organ == EOrgan::Brain || Organ == EOrgan::Eyes || Organ == EOrgan::Ears ? ERegion::Head : ERegion::Chest;
	}

	bool FPatient::Open(ERegion Region)
	{
		bool& bOpen = Regions[static_cast<int32>(Region)].bOpen;
		if (bOpen || !CanOpen(Region))
		{
			return false;
		}
		bOpen = true;
		return true;
	}

	bool FPatient::Close(ERegion Region)
	{
		bool& bOpen = Regions[static_cast<int32>(Region)].bOpen;
		const bool bWasOpen = bOpen;
		bOpen = false;
		return bWasOpen;
	}

	bool FPatient::RepairOrgan(EOrgan Organ)
	{
		if (!IsOpen(RegionOf(Organ)) || GetOrgan(Organ).bMissing || GetOrgan(Organ).Damage <= 0)
		{
			return false;
		}
		SetOrgan(Organ, FOrganState());
		return true;
	}

	bool FPatient::RepairWound(int32 Index)
	{
		if (!Wounds.IsValidIndex(Index) || !Wounds[Index].bDressed)
		{
			return false;
		}
		const FWound Wound = Wounds[Index];
		FRegionState& Region = Regions[static_cast<int32>(Wound.Region)];
		double& Channel = Wound.Type == EDamageType::Burn ? Region.Burn : Region.Brute;
		Channel = FMath::Max(0.0, Channel - Wound.Damage);
		Wounds.RemoveAt(Index);
		return true;
	}

	double FPatient::GetOldDamage(ERegion Region) const
	{
		double Known = 0;
		for (const FWound& Wound : Wounds)
		{
			Known += Wound.Region == Region ? Wound.Damage : 0;
		}
		const double Old = GetRegionDamage(Region) - Known;
		return Old > 0.01 ? Old : 0;
	}

	bool FPatient::RepairOldDamage(ERegion Region)
	{
		const double Old = GetOldDamage(Region);
		FRegionState& State = Regions[static_cast<int32>(Region)];
		const double FromBrute = FMath::Min(Old, State.Brute);
		State.Brute -= FromBrute;
		State.Burn = FMath::Max(0.0, State.Burn - (Old - FromBrute));
		State.TourniquetDamage = 0;
		return Old > 0;
	}

	bool FPatient::RemoveOrgan(EOrgan Organ, FOrganState& OutRemoved)
	{
		if (!IsOpen(RegionOf(Organ)) || GetOrgan(Organ).bMissing)
		{
			return false;
		}
		OutRemoved = GetOrgan(Organ);
		FOrganState Empty;
		Empty.Damage = MaxOrganDamage;
		Empty.bDestroyed = Empty.bMissing = true;
		SetOrgan(Organ, Empty);
		return true;
	}

	bool FPatient::InstallOrgan(EOrgan Organ, const FOrganState& NewOrgan)
	{
		if (!IsOpen(RegionOf(Organ)) || !GetOrgan(Organ).bMissing || NewOrgan.bMissing)
		{
			return false;
		}
		SetOrgan(Organ, NewOrgan);
		bPreserved &= Organ != EOrgan::Brain;
		return true;
	}

	bool FPatient::WouldSever(const FHit& Hit) const
	{
		return Hit.bBlast && IsLimb(Hit.Region) && !IsMissing(Hit.Region) && Hit.Damage >= Config->LimbSeversAt;
	}

	bool FPatient::RemoveLimb(ERegion Limb, bool bSurgical, FLimbState& OutRemoved)
	{
		FRegionState& Region = Regions[static_cast<int32>(Limb)];
		if (!IsLimb(Limb) || Region.bMissing)
		{
			return false;
		}
		OutRemoved = { Region.Brute, Region.Burn, Region.BoneDamage, Region.bFractured };
		Wounds.RemoveAll([&](const FWound& Wound) { return Wound.Region == Limb; });
		FRegionState Stump;
		Stump.bMissing = true;
		if (!bSurgical)
		{
			Stump.bTourniquet = Region.bTourniquet;
			Stump.Brute = Config->StumpDamage;
			FWound& Wound = Wounds.AddDefaulted_GetRef();
			Wound.Region = Limb;
			Wound.Tier = EWoundTier::Critical;
			Wound.Damage = Config->StumpDamage;
			Wound.FlowMlMin = Config->StumpFlowMlMin;
			Wound.bArterial = Wound.bNeedsPacking = true;
		}
		Region = Stump;
		return true;
	}

	bool FPatient::AttachLimb(ERegion Limb, const FLimbState& NewLimb)
	{
		if (!IsLimb(Limb) || !IsMissing(Limb))
		{
			return false;
		}
		Wounds.RemoveAll([&](const FWound& Wound) { return Wound.Region == Limb; });
		FRegionState New;
		New.Brute = NewLimb.Brute;
		New.Burn = NewLimb.Burn;
		New.BoneDamage = NewLimb.BoneDamage;
		New.bFractured = NewLimb.bFractured;
		Regions[static_cast<int32>(Limb)] = New;
		return true;
	}

	bool FPatient::Cpr()
	{
		if (Vital != EVitalState::Arrest || bCprUsed)
		{
			return false;
		}
		bCprUsed = true;
		WindowRemainingSec += Config->CprExtensionSec;
		return true;
	}

	void FPatient::Transfuse(FName BagType, double Ml)
	{
		if (Vital == EVitalState::UnviableBody || Ml <= 0)
		{
			return;
		}
		SetBloodMl(BloodMl + Ml);
		const TSet<FName>* Accepted = Config->BloodCompatibility.Find(BloodType);
		if (!Accepted || !Accepted->Contains(BagType))
		{
			AddToxin(Config->IncompatibleToxPer100Ml * Ml / 100.0);
		}
	}

	bool FPatient::Revive()
	{
		if (Vital != EVitalState::Arrest || GetOrgan(EOrgan::Brain).bDestroyed || GetOrgan(EOrgan::Heart).bMissing)
		{
			return false;
		}
		DamageOrgan(EOrgan::Heart, Config->DefibHeartDamage);
		OxygenDamage = Config->OxyAfterDefib;
		WindowRemainingSec = 0; // the next arrest starts a full window
		Vital = EVitalState::Circulating;
		return true;
	}

	void FPatient::SetOrgan(EOrgan Organ, const FOrganState& NewState)
	{
		Organs[static_cast<int32>(Organ)] = NewState;
		if (NewState.bDestroyed && (Organ == EOrgan::Brain || Organ == EOrgan::Heart))
		{
			Arrest();
		}
	}

	void FPatient::SetBloodMl(double Ml)
	{
		BloodMl = FMath::Clamp(Ml, 0.0, Config->BloodVolumeMl);
	}

	// ---- Queries ----

	bool FPatient::IsConscious() const
	{
		return Vital == EVitalState::Circulating && OxygenDamage < Config->OxyBlackout && !IsSedated();
	}

	ECondition FPatient::GetCondition() const
	{
		if (Vital == EVitalState::UnviableBody) return ECondition::UnviableBody;
		if (Vital == EVitalState::Arrest) return ECondition::Arrest;
		if (!IsConscious()) return ECondition::Unconscious;
		if (OxygenDamage >= Config->OxyDelirium) return ECondition::Delirious;

		const bool bLimbDamage = GetLimbLoad(ERegion::ArmL) > 0 || GetLimbLoad(ERegion::ArmR) > 0
			|| GetLimbLoad(ERegion::LegL) > 0 || GetLimbLoad(ERegion::LegR) > 0;
		return OxygenDamage >= Config->OxyBlur || bLimbDamage ? ECondition::Impaired : ECondition::Healthy;
	}

	bool FPatient::IsOrganImpaired(EOrgan Organ) const
	{
		const FOrganState& State = GetOrgan(Organ);
		return !State.bDestroyed && State.Damage >= Rules(Organ).DamagedAt;
	}

	double FPatient::GetBleedMlMin() const
	{
		if (Vital == EVitalState::UnviableBody)
		{
			return 0;
		}
		double Total = 0;
		for (const FWound& Wound : Wounds)
		{
			if (!Wound.bDressed && !Regions[static_cast<int32>(Wound.Region)].bTourniquet)
			{
				Total += Wound.FlowMlMin * (Wound.bPacked ? Config->PackedFlowFraction : 1.0);
			}
		}
		for (const FRegionState& Region : Regions)
		{
			Total += Region.bOpen ? Config->IncisionFlowMlMin : 0.0;
		}
		return Vital == EVitalState::Arrest ? Total * Config->ArrestFlowFraction : Total;
	}

	double FPatient::GetLungOutput(EOrgan Lung) const
	{
		if (GetOrgan(Lung).bDestroyed)
		{
			return 0;
		}
		return Config->BrainOxyPerSec * (IsOrganImpaired(Lung) ? Config->LungDamagedOutput : 1.0);
	}

	double FPatient::GetOxygenBalance() const
	{
		const double Demand = Config->BrainOxyPerSec * (IsOrganImpaired(EOrgan::Brain) ? Config->BrainDamagedDemandMultiplier : 1.0);
		if (Vital != EVitalState::Circulating)
		{
			return -Demand;
		}
		if (GetOrgan(EOrgan::Heart).bDestroyed)
		{
			return -Config->HeartDestroyedOxyPerMin / 60.0;
		}

		double Supply = GetLungOutput(EOrgan::LungL) + GetLungOutput(EOrgan::LungR);
		double Penalty = 0;
		if (IsOrganImpaired(EOrgan::Heart))
		{
			Supply = FMath::Min(Demand, Supply);
			Penalty = Config->HeartDamagedOxyPerMin / 60.0;
		}
		for (const auto& Entry : Drugs)
		{
			const EDose Dose = GetDose(Entry.Key);
			if (Dose != EDose::Safe)
			{
				const FDrugRules& Drug = Config->Drugs[Entry.Key];
				Penalty += Dose == EDose::Critical ? Drug.CriticalOxyPerSec : Drug.OverdoseOxyPerSec; // breathing slows
			}
		}
		// Delivery falls linearly to zero at the critical blood fraction.
		const double Loss = FMath::Clamp(1.0 - BloodMl / Config->BloodVolumeMl, 0.0, 1.0);
		const double Delivery = FMath::Clamp(1.0 - Loss / (1.0 - Config->CriticalBloodFraction), 0.0, 1.0);
		return Supply * Delivery + ExternalOxyPerSec - Demand - Penalty;
	}

	double FPatient::GetRegionDamage(ERegion Region) const
	{
		const FRegionState& State = Regions[static_cast<int32>(Region)];
		return State.Brute + State.Burn;
	}

	double FPatient::GetLimbLoad(ERegion Region) const
	{
		return IsMissing(Region) ? 1.0 : FMath::Clamp(GetRegionDamage(Region) / Config->LimbFailure, 0.0, 1.0);
	}

	int32 FPatient::GetFunctionalArms() const
	{
		return (GetLimbLoad(ERegion::ArmL) < 1 ? 1 : 0) + (GetLimbLoad(ERegion::ArmR) < 1 ? 1 : 0);
	}

	bool FPatient::IsCrawlOnly() const
	{
		// A missing leg has no stopgap (section 3).
		return IsMissing(ERegion::LegL) || IsMissing(ERegion::LegR) || (GetLimbLoad(ERegion::LegL) >= 1 && GetLimbLoad(ERegion::LegR) >= 1);
	}

	EWoundTier FPatient::TierForDamage(double Damage) const
	{
		if (Damage >= Config->WoundTierMinDamage[static_cast<int32>(EWoundTier::Critical)]) return EWoundTier::Critical;
		if (Damage >= Config->WoundTierMinDamage[static_cast<int32>(EWoundTier::Moderate)]) return EWoundTier::Moderate;
		return EWoundTier::Minor;
	}
}
