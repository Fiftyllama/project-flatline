#pragma once

#include "CoreMinimal.h"
#include "MedicalTypes.h"

namespace Flatline::Medical
{
	/** One hit makes one wound. Wounds bleed over time and never remove blood instantly. */
	struct FWound
	{
		ERegion Region = ERegion::Chest;
		EDamageType Type = EDamageType::Brute;
		EWoundTier Tier = EWoundTier::Minor;
		double Damage = 0;
		double FlowMlMin = 0;
		bool bArterial = false; // needs suturing; a dressing will not hold
		bool bNeedsPacking = false;
		bool bPacked = false;
		bool bDressed = false;
		double TreatedSec = 0; // since it was dressed or sutured
	};

	/** A swappable unit: a transplant is an assignment. */
	struct FOrganState
	{
		double Damage = 0;
		bool bDestroyed = false;
		bool bMissing = false; // taken out; always destroyed as well, so every effect of losing it applies
	};

	/** A limb, on a body or off it. */
	struct FLimbState
	{
		double Brute = 0;
		double Burn = 0;
		double BoneDamage = 0;
		bool bFractured = false;
	};

	struct FHit
	{
		ERegion Region = ERegion::Chest;
		double Damage = 0;
		EDamageType Type = EDamageType::Brute;
		/** Set only when the shot physically intersected the organ volume. */
		TOptional<EOrgan> Organ;
		TOptional<FImpactProfile> Profile;
		/** The shot passed through the region's bone / artery. */
		bool bBone = false;
		bool bArtery = false;
		/** Explosions only: strong enough, it takes a limb off. Bullets never do. */
		bool bBlast = false;
	};

	/**
	 * Server-side physiology of one body (medical-system-v1.md sections 1-4 and 11.1).
	 * No actors, no replication, no rendering: the owning actor ticks it and replicates what others may observe.
	 */
	class FLATLINEMEDICAL_API FPatient
	{
	public:
		explicit FPatient(TSharedRef<const FMedicalConfig> InConfig, FName InBloodType = FName(TEXT("O-")));

		/** Advances the simulation. Long intervals are split so the result does not depend on frame rate. */
		void Tick(double DeltaSeconds);

		// Harm
		void TakeHit(const FHit& Hit);
		void AddToxin(double Amount);
		void AddOxygenDamage(double Amount);
		void DamageOrgan(EOrgan Organ, double Amount);
		void Arrest();

		// Care
		bool PackWound(int32 Index);
		bool DressWound(int32 Index);
		/** The only thing that closes an arterial wound. */
		bool SutureWound(int32 Index);
		/** Dresses the fastest-bleeding wound that can take a dressing, optionally in one region. */
		bool DressWorst(TOptional<ERegion> Region = {});
		void SetTourniquet(ERegion Limb, bool bApplied);
		/** Stops fracture pain and further damage. The bone stays broken. */
		bool Splint(ERegion Limb);
		/** Mends the bone. Body damage to the limb remains. */
		bool SetFracture(ERegion Limb);
		void Transfuse(FName BagType, double Ml);
		/** Extends the window once per arrest. Holding the window is bUnderActiveTreatment. */
		bool Cpr();
		/** Defib. Fails on an unviable body or a destroyed brain, or with no heart to shock. A destroyed heart does not block it. */
		bool Revive();
		void SetOrgan(EOrgan Organ, const FOrganState& NewState);

		void GiveDrug(FName Drug, double Units);
		/** Surgery. Organs can only be repaired through an open incision in their region. */
		bool Open(ERegion Region);
		bool Close(ERegion Region);
		bool RepairOrgan(EOrgan Organ);
		/** Surgery on a treated wound: the wound and its damage are gone, and its pain with them. */
		bool RepairWound(int32 Index);
		/** The same for damage that has no wound of its own. */
		bool RepairOldDamage(ERegion Region);
		double GetOldDamage(ERegion Region) const;
		/** Takes the organ out as it is. The slot stays empty until something is put in. */
		bool RemoveOrgan(EOrgan Organ, FOrganState& OutRemoved);
		bool InstallOrgan(EOrgan Organ, const FOrganState& NewOrgan);

		/** Whether this hit takes the limb off. The caller then severs it instead of applying the hit. */
		bool WouldSever(const FHit& Hit) const;
		/** Takes a limb off as it is. Surgery leaves a closed stump; anything else leaves an open artery. */
		bool RemoveLimb(ERegion Limb, bool bSurgical, FLimbState& OutRemoved);
		/** Closes the stump and puts the limb on, with whatever damage it has. */
		bool AttachLimb(ERegion Limb, const FLimbState& NewLimb);
		bool IsMissing(ERegion Region) const { return Regions[static_cast<int32>(Region)].bMissing; }

		/** Live tuning: continue under new rules. */
		void SetConfig(TSharedRef<const FMedicalConfig> NewConfig) { Config = MoveTemp(NewConfig); }

		// Inputs owned by the adapter
		bool bSprinting = false;
		bool bMoving = false;
		bool bUnderActiveTreatment = false;
		bool bUnderKnife = false;
		/** A grown body waiting for its first brain: nothing changes in it, so its revival window does not run out. */
		bool bPreserved = false;
		double ExternalOxyPerSec = 0;

		// State
		EVitalState GetVitalState() const { return Vital; }
		ECondition GetCondition() const;
		bool IsCirculating() const { return Vital == EVitalState::Circulating; }
		/** Decided only by OXY, blood, the brain and anaesthetic. Never by pain. */
		bool IsConscious() const;
		double GetBloodMl() const { return BloodMl; }
		void SetBloodMl(double Ml);
		double GetToxin() const { return Toxin; }
		double GetOxygenDamage() const { return OxygenDamage; }
		double GetStamina() const { return Stamina; }
		bool IsExhausted() const { return bExhausted; }
		double GetWindowRemainingSec() const { return WindowRemainingSec; }
		FName GetBloodType() const { return BloodType; }
		const TArray<FWound>& GetWounds() const { return Wounds; }
		const FOrganState& GetOrgan(EOrgan Organ) const { return Organs[static_cast<int32>(Organ)]; }
		bool IsOrganImpaired(EOrgan Organ) const;

		double GetBleedMlMin() const;
		/** Net OXY recovery per second; negative means oxygen damage is building. */
		double GetOxygenBalance() const;
		double GetRegionDamage(ERegion Region) const;
		/** Part of the region's damage caused by a tourniquet left on too long. */
		double GetTourniquetDamage(ERegion Region) const { return Regions[static_cast<int32>(Region)].TourniquetDamage; }
		bool IsFractured(ERegion Region) const { return Regions[static_cast<int32>(Region)].bFractured; }
		bool IsSplinted(ERegion Region) const { return Regions[static_cast<int32>(Region)].bSplinted; }
		bool IsOpen(ERegion Region) const { return Regions[static_cast<int32>(Region)].bOpen; }
		static bool CanOpen(ERegion Region) { return Region == ERegion::Head || Region == ERegion::Chest; }
		static ERegion RegionOf(EOrgan Organ);

		const TMap<FName, double>& GetDrugs() const { return Drugs; }
		EDose GetDose(FName Drug) const;
		double GetPainRelief() const;
		bool IsSedated() const;
		/** Chance that a surgical step fails because the patient feels it. Zero if out cold or fully relieved. */
		double GetFlinchChance() const;
		/** Felt pain, 0-100. */
		double GetPain() const { return Pain; }
		bool HasTourniquet(ERegion Region) const { return Regions[static_cast<int32>(Region)].bTourniquet; }
		double GetLimbLoad(ERegion Region) const;
		int32 GetFunctionalArms() const;
		bool IsCrawlOnly() const;

	private:
		struct FRegionState
		{
			double Brute = 0;
			double Burn = 0;
			double TourniquetDamage = 0;
			double TourniquetSec = 0;
			bool bTourniquet = false;
			double BoneDamage = 0;
			bool bFractured = false;
			bool bSplinted = false;
			bool bOpen = false;
			bool bMissing = false; // a limb that is gone; the rest describes the stump
		};

		void Step(double Dt);
		void StepTourniquets(double Dt);
		void StepFractures(double Dt);
		void StepDrugs(double Dt);
		void StepPain(double Dt);
		void DamageBone(ERegion Limb, double Amount);
		double GetPainSource() const;
		void StepOxygen(double Dt);
		void StepToxin(double Dt);
		void ArrestIfOxygenFailed();
		double GetLungOutput(EOrgan Lung) const;
		EWoundTier TierForDamage(double Damage) const;
		const FOrganRules& Rules(EOrgan Organ) const { return Config->Organs[static_cast<int32>(Organ)]; }

		TSharedRef<const FMedicalConfig> Config;
		FName BloodType;
		EVitalState Vital = EVitalState::Circulating;
		double BloodMl = 0;
		double Toxin = 0;
		double OxygenDamage = 0;
		double Stamina = 100;
		bool bExhausted = false;
		double Pain = 0;
		bool bCprUsed = false;
		double WindowRemainingSec = 0;
		TMap<FName, double> Drugs; // units in the blood
		TArray<FWound> Wounds;
		FRegionState Regions[NumRegions];
		FOrganState Organs[NumOrgans];
	};
}
