#include "MedicalTables.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Flatline::Content
{
	using namespace Medical;

	namespace
	{
		/** A JSON object that knows its path, so errors name the exact table and key. */
		struct FTable
		{
			TSharedPtr<FJsonObject> Object;
			FString Path;
			TArray<FString>& Errors;

			double Number(const TCHAR* Key) const
			{
				double Value = 0;
				if (Object && !Object->TryGetNumberField(Key, Value))
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: missing or not a number"), *Path, Key));
				}
				return Value;
			}

			double Positive(const TCHAR* Key) const
			{
				const double Value = Number(Key);
				if (Object && Value <= 0)
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: must be greater than zero"), *Path, Key));
				}
				return Value;
			}

			bool Bool(const TCHAR* Key) const
			{
				bool bValue = false;
				if (Object && !Object->TryGetBoolField(Key, bValue))
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: missing or not a boolean"), *Path, Key));
				}
				return bValue;
			}

			FTable Child(const TCHAR* Key) const
			{
				const TSharedPtr<FJsonObject>* Found = nullptr;
				const FString ChildPath = Path + TEXT(".") + Key;
				if (Object && !Object->TryGetObjectField(Key, Found))
				{
					Errors.Add(ChildPath + TEXT(": missing or not an object"));
				}
				return { Found ? *Found : nullptr, ChildPath, Errors };
			}
		};

		FTable LoadTable(const FString& Dir, const TCHAR* Name, TArray<FString>& Errors)
		{
			const FString File = Dir / (FString(Name) + TEXT(".json"));
			FString Text;
			TSharedPtr<FJsonObject> Object;
			if (!FFileHelper::LoadFileToString(Text, *File))
			{
				Errors.Add(File + TEXT(": cannot be read"));
			}
			else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) || !Object)
			{
				Object = nullptr;
				Errors.Add(File + TEXT(": invalid JSON"));
			}
			return { Object, Name, Errors };
		}

		void ReadPhysiology(const FTable& T, FMedicalConfig& C)
		{
			C.BloodVolumeMl = T.Positive(TEXT("blood_volume_ml"));
			C.CriticalBloodFraction = T.Number(TEXT("critical_blood_fraction"));
			if (C.CriticalBloodFraction < 0 || C.CriticalBloodFraction >= 1)
			{
				T.Errors.Add(T.Path + TEXT(".critical_blood_fraction: must be at least 0 and below 1"));
			}
			C.BleedPerDamageMlMin = T.Number(TEXT("bleed_rate_per_damage_ml_min"));
			C.BurnBleedFactor = T.Number(TEXT("bleed_burn_factor"));
			C.ArrestFlowFraction = T.Number(TEXT("arrest_flow_fraction"));
			C.PackedFlowFraction = T.Number(TEXT("packed_flow_fraction"));
			C.PackingThreshold = T.Number(TEXT("packing_threshold"));
			C.OxyBlur = T.Positive(TEXT("oxy_blur"));
			C.OxyDelirium = T.Positive(TEXT("oxy_delirium"));
			C.OxyBlackout = T.Positive(TEXT("oxy_blackout"));
			C.OxyArrest = T.Positive(TEXT("oxy_arrest"));
			C.OxyAfterDefib = T.Number(TEXT("oxy_defib"));
			C.BrainOxyPerSec = T.Positive(TEXT("brain_oxy_s"));
			C.StaminaCostPerSec = T.Number(TEXT("stamina_cost_s"));
			C.StaminaPerOxy = T.Positive(TEXT("stamina_per_oxy"));
			C.LimbFailure = T.Positive(TEXT("limb_failure"));
			C.TourniquetDelaySec = T.Number(TEXT("tourniquet_delay_s"));
			C.TourniquetDamagePerSec = T.Number(TEXT("tourniquet_damage_s"));
		}

		void ReadOrgans(const FTable& Organs, const FTable& ToxRates, FMedicalConfig& C)
		{
			struct FSlot { EOrgan Organ; const TCHAR* Table; const TCHAR* Slot; bool bStaged; };
			const FSlot Slots[] = {
				{ EOrgan::Brain, TEXT("brain"), TEXT("brain"), true },
				{ EOrgan::Heart, TEXT("heart"), TEXT("heart"), true },
				{ EOrgan::LungL, TEXT("lungs"), TEXT("lung_l"), true },
				{ EOrgan::LungR, TEXT("lungs"), TEXT("lung_r"), true },
				{ EOrgan::Liver, TEXT("liver"), TEXT("liver"), true },
				{ EOrgan::Eyes, TEXT("eyes"), TEXT("eyes"), false },
				{ EOrgan::Ears, TEXT("ears"), TEXT("ears"), false },
			};
			static_assert(UE_ARRAY_COUNT(Slots) == NumOrgans);
			for (const FSlot& Slot : Slots)
			{
				const FTable T = Organs.Child(Slot.Table);
				FOrganRules& Rules = C.Organs[static_cast<int32>(Slot.Organ)];
				Rules.DamagedAt = T.Positive(TEXT("damaged_at"));
				Rules.DestroyedAt = T.Positive(TEXT("destroyed_at"));
				Rules.ProfileHits = Slot.bStaged ? static_cast<int32>(T.Positive(TEXT("profile_hits"))) : 0;
				Rules.ToxDamagePerMin = ToxRates.Number(Slot.Slot);
			}
			C.BrainDamagedDemandMultiplier = Organs.Child(TEXT("brain")).Number(TEXT("demand_multiplier"));
			C.LungDamagedOutput = Organs.Child(TEXT("lungs")).Number(TEXT("damaged_output"));

			const FTable Heart = Organs.Child(TEXT("heart"));
			C.HeartDamagedOxyPerMin = Heart.Number(TEXT("oxy_rate_damaged_per_min"));
			C.HeartDestroyedOxyPerMin = Heart.Number(TEXT("oxy_rate_destroyed_per_min"));
			C.DefibHeartDamage = Heart.Number(TEXT("defib_shock_damage"));

			const FTable Liver = Organs.Child(TEXT("liver"));
			C.LiverFilterPerMin = Liver.Number(TEXT("tox_filter_per_min"));
			C.LiverDestroyedToxPerMin = Liver.Number(TEXT("tox_rate_destroyed_per_min"));
		}

		void ReadWoundTiers(const FTable& Tiers, FMedicalConfig& C)
		{
			const TCHAR* Names[] = { TEXT("minor"), TEXT("moderate"), TEXT("critical") };
			static_assert(UE_ARRAY_COUNT(Names) == NumWoundTiers);
			for (int32 i = 0; i < NumWoundTiers; ++i)
			{
				const FTable T = Tiers.Child(Names[i]);
				const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
				if (T.Object && (!T.Object->TryGetArrayField(TEXT("damage_range"), Range) || Range->Num() != 2
					|| !(*Range)[0]->TryGetNumber(C.WoundTierMinDamage[i])))
				{
					T.Errors.Add(T.Path + TEXT(".damage_range: expected [min, max]"));
				}
			}
		}

		void ReadBlood(const FTable& T, FMedicalConfig& C)
		{
			C.IncompatibleToxPer100Ml = T.Number(TEXT("incompatible_tox_per_100ml"));
			const TArray<TSharedPtr<FJsonValue>>* Types = nullptr;
			if (T.Object && !T.Object->TryGetArrayField(TEXT("types"), Types))
			{
				T.Errors.Add(T.Path + TEXT(".types: missing or not an array"));
			}
			if (!Types)
			{
				return;
			}
			const FTable Compatibility = T.Child(TEXT("compatibility"));
			for (const TSharedPtr<FJsonValue>& Type : *Types)
			{
				const FString Name = Type->AsString();
				TArray<FString> Accepted;
				if (Compatibility.Object && !Compatibility.Object->TryGetStringArrayField(Name, Accepted))
				{
					T.Errors.Add(FString::Printf(TEXT("%s.%s: missing or not a string array"), *Compatibility.Path, *Name));
				}
				TSet<FName>& Set = C.BloodCompatibility.Add(FName(*Name));
				for (const FString& Bag : Accepted)
				{
					Set.Add(FName(*Bag));
				}
			}
		}

		void ReadImpactProfiles(const FTable& Root, TMap<FName, FImpactProfile>& Out)
		{
			if (!Root.Object)
			{
				return;
			}
			for (const auto& Family : Root.Object->Values)
			{
				const FString FamilyName(*Family.Key);
				const FTable Rounds = Root.Child(*FamilyName);
				if (!Rounds.Object)
				{
					continue;
				}
				for (const auto& Round : Rounds.Object->Values)
				{
					const FString RoundName(*Round.Key);
					const FTable T = Rounds.Child(*RoundName);
					FImpactProfile Profile;
					Profile.Brute = T.Number(TEXT("brute"));
					Profile.Internal = T.Number(TEXT("internal"));
					Profile.FlowMlMin = T.Number(TEXT("flow"));
					Profile.bDeep = T.Bool(TEXT("deep"));
					Out.Add(FName(*(FamilyName + TEXT(".") + RoundName)), Profile);
				}
			}
			if (Out.IsEmpty())
			{
				Root.Errors.Add(Root.Path + TEXT(": no profiles"));
			}
		}
	}

	FString GetMedicalDataDir()
	{
		const FString Canonical = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../../tools/medsim/data"));
		return IFileManager::Get().DirectoryExists(*Canonical) ? Canonical : FPaths::ProjectContentDir() / TEXT("MedicalData");
	}

	bool LoadMedicalTables(const FString& Dir, FMedicalTables& Out, TArray<FString>& OutErrors)
	{
		Out = FMedicalTables();
		OutErrors.Reset();
		FMedicalConfig& C = Out.Config;

		const FTable Physiology = LoadTable(Dir, TEXT("physiology"), OutErrors);
		ReadPhysiology(Physiology, C);
		ReadOrgans(LoadTable(Dir, TEXT("organs"), OutErrors).Child(TEXT("organs")), Physiology.Child(TEXT("tox_organ_rates")), C);

		const FTable Window = LoadTable(Dir, TEXT("revive_rules"), OutErrors).Child(TEXT("window_rules"));
		C.WindowSec = Window.Positive(TEXT("length_min")) * 60.0;
		C.WindowTreatedFactor = Window.Number(TEXT("hold_factor_active_treatment"));

		ReadWoundTiers(LoadTable(Dir, TEXT("wounds"), OutErrors).Child(TEXT("wound_tiers")), C);
		ReadBlood(LoadTable(Dir, TEXT("blood_types"), OutErrors), C);
		ReadImpactProfiles(LoadTable(Dir, TEXT("impact_profiles"), OutErrors), Out.ImpactProfiles);
		return OutErrors.IsEmpty();
	}
}
