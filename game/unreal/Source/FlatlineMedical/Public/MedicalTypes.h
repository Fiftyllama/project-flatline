#pragma once

#include "CoreMinimal.h"

namespace Flatline::Medical
{
	enum class ERegion : uint8 { Head, Chest, Groin, ArmL, ArmR, LegL, LegR, Count };
	enum class EOrgan : uint8 { Brain, Heart, LungL, LungR, Liver, Eyes, Ears, Count };
	enum class EDamageType : uint8 { Brute, Burn };
	enum class EWoundTier : uint8 { Minor, Moderate, Critical, Count };

	inline constexpr int32 NumRegions = static_cast<int32>(ERegion::Count);
	inline constexpr int32 NumOrgans = static_cast<int32>(EOrgan::Count);
	inline constexpr int32 NumWoundTiers = static_cast<int32>(EWoundTier::Count);

	/** What the body is doing. Consciousness is derived from this plus OXY, never stored separately. */
	enum class EVitalState : uint8
	{
		Circulating,
		Arrest,       // heart and brain stopped; revival window running
		UnviableBody, // window expired; the brain can still be recovered
	};

	/** Body rungs of the state ladder (medical-system-v1.md 11.1). Brain-only rungs belong to the brain, not the body. */
	enum class ECondition : uint8 { Healthy, Impaired, Delirious, Unconscious, Arrest, UnviableBody };

	/** Per-organ tuning. Fields that do not apply to an organ stay zero. */
	struct FOrganRules
	{
		double DamagedAt = 0;
		double DestroyedAt = 0;
		int32 ProfileHits = 0;        // direct hits to destroy; 0 = use the round's internal damage
		double ToxDamagePerMin = 0;   // organ points per minute per 100 toxin
	};

	/** Effects of one pain tier. Pain changes how a soldier feels and acts, never whether they survive. */
	struct FPainTier
	{
		FString Name;
		double At = 0;        // percent of maximum pain
		double Speed = 1;
		double Handling = 1;  // multiplies reload, sight and care times
		double ShakeDeg = 0;
		double Vignette = 0;
		int32 MinStance = 0;
		bool bCollapse = false;
	};

	/** One medicine. It sits in the blood as an amount in units and wears off at a steady rate (CM metabolism). */
	struct FDrugRules
	{
		FString Name;
		int32 Tier = 1;               // who may give it
		double WearsOffPerMin = 0;
		double OverdoseAt = 0;
		double CriticalAt = 0;
		double PainRelief = 0;        // points of pain hidden; only the strongest drug counts
		double SedatesAt = 0;         // units that put a patient under; 0 = never
		double ToxPerMin = 0;         // negative clears toxin
		double OxyPerSec = 0;         // negative heals OXY
		double PurgePerMin = 0;       // units of every other drug it clears
		double OverdoseToxPerMin = 0;
		double OverdoseOxyPerSec = 0;
		double CriticalToxPerMin = 0; // replaces the overdose rate
		double CriticalOxyPerSec = 0;
	};

	enum class EDose : uint8 { Safe, Overdose, Critical };

	/** Every tuning value the core uses. Filled from the canonical tables; there are no fallback values here. */
	struct FMedicalConfig
	{
		double BloodVolumeMl = 0;
		double CriticalBloodFraction = 0;
		double BleedPerDamageMlMin = 0;
		double BurnBleedFactor = 0;
		double ArrestFlowFraction = 0;
		double PackedFlowFraction = 0;
		double PackingThreshold = 0;

		double OxyBlur = 0;
		double OxyDelirium = 0;
		double OxyBlackout = 0;
		double OxyArrest = 0;
		double OxyAfterDefib = 0;
		double BrainOxyPerSec = 0;
		double StaminaCostPerSec = 0;
		double StaminaPerOxy = 0;

		double LimbFailure = 0;
		double TourniquetDelaySec = 0;
		double TourniquetDamagePerSec = 0;

		FOrganRules Organs[NumOrgans];
		double LimbSeversAt = 0;              // damage of one blast
		double StumpDamage = 0;
		double StumpFlowMlMin = 0;
		double OrganDecayPerMin = 0;
		double BrainRepairPerMin = 0;         // in brain storage          // damage to an organ outside a body and not kept cold
		double BrainDamagedDemandMultiplier = 0;
		double LungDamagedOutput = 0;
		double HeartDamagedOxyPerMin = 0;
		double HeartDestroyedOxyPerMin = 0;
		double DefibHeartDamage = 0;
		double LiverFilterPerMin = 0;
		double LiverDestroyedToxPerMin = 0;

		double BoneBreaksAt = 0;              // damage from hits on the bone itself
		double ArteryFlowMlMin = 0;           // added to a wound that opens an artery
		double LegSlowdown = 0;               // share of speed lost at full leg damage
		double FractureWalkDamagePerSec = 0;  // moving on an unsplinted broken leg

		double PainPerBrute = 0;
		double PainPerBurn = 0;
		double PainPerToxin = 0;
		double PainOtherShare = 0;            // of every source but the worst
		double PainSettledFactor = 0;         // left of a treated wound's pain in the long run
		double PainSettleSec = 0;
		double PainDressedFactor = 0;
		double PainFracture = 0;
		double PainSplintedFactor = 0;
		double PainRisePerSec = 0;
		double PainFallPerSec = 0;
		TArray<FPainTier> PainTiers;          // ascending; the first starts at zero

		const FPainTier& PainTierFor(double Pain) const
		{
			int32 i = PainTiers.Num() - 1;
			while (i > 0 && Pain < PainTiers[i].At)
			{
				--i;
			}
			return PainTiers[i];
		}

		TMap<FName, FDrugRules> Drugs;

		double SurgeryReliefNeeded = 0;   // pain relief that makes surgery painless while awake
		double SurgeryPain = 0;           // while someone cuts
		double IncisionPain = 0;          // while a region lies open
		double IncisionFlowMlMin = 0;
		double SurgeryFlinchChance = 0;   // chance that a step fails on a patient with no relief at all

		double WindowSec = 0;
		double WindowTreatedFactor = 0;
		double CprExtensionSec = 0;

		double WoundTierMinDamage[NumWoundTiers] = {};

		TMap<FName, TSet<FName>> BloodCompatibility; // patient type -> accepted bag types
		double IncompatibleToxPer100Ml = 0;
		double BloodBagMl = 0;
	};

	/** Wound data for one round type (impact_profiles.json). */
	struct FImpactProfile
	{
		double Brute = 0;
		double Internal = 0;
		double FlowMlMin = 0;
		bool bDeep = false;
		/** Set by the weapon: a direct heart hit arrests and a direct brain hit destroys. */
		bool bCritical = false;
	};
}
