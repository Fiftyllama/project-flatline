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

			FString String(const TCHAR* Key) const
			{
				FString Value;
				if (Object && !Object->TryGetStringField(Key, Value))
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: missing or not a string"), *Path, Key));
				}
				return Value;
			}

			FVector Vector(const TCHAR* Key) const
			{
				FVector Value = FVector::ZeroVector;
				const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
				if (Object && (!Object->TryGetArrayField(Key, Items) || Items->Num() != 3 || !(*Items)[0]->TryGetNumber(Value.X)
					|| !(*Items)[1]->TryGetNumber(Value.Y) || !(*Items)[2]->TryGetNumber(Value.Z)))
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: expected [x, y, z]"), *Path, Key));
				}
				return Value;
			}

			TArray<FTable> Rows(const TCHAR* Key) const
			{
				TArray<FTable> Out;
				const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
				if (Object && (!Object->TryGetArrayField(Key, Items) || Items->IsEmpty()))
				{
					Errors.Add(FString::Printf(TEXT("%s.%s: missing or empty array"), *Path, Key));
				}
				for (int32 i = 0; Items && i < Items->Num(); ++i)
				{
					const TSharedPtr<FJsonObject>* Row = nullptr;
					const FString RowPath = FString::Printf(TEXT("%s.%s[%d]"), *Path, Key, i);
					if (!(*Items)[i]->TryGetObject(Row))
					{
						Errors.Add(RowPath + TEXT(": not an object"));
						continue;
					}
					Out.Add({ *Row, RowPath, Errors });
				}
				return Out;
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

	namespace
	{
		void ReadAnatomy(const FTable& T, FAnatomy& Out)
		{
			static const TMap<FString, ERegion> RegionNames = {
				{ TEXT("head"), ERegion::Head }, { TEXT("chest"), ERegion::Chest }, { TEXT("groin"), ERegion::Groin },
				{ TEXT("arm_l"), ERegion::ArmL }, { TEXT("arm_r"), ERegion::ArmR }, { TEXT("leg_l"), ERegion::LegL }, { TEXT("leg_r"), ERegion::LegR } };
			static const TMap<FString, EOrgan> OrganNames = {
				{ TEXT("brain"), EOrgan::Brain }, { TEXT("heart"), EOrgan::Heart }, { TEXT("lung_l"), EOrgan::LungL },
				{ TEXT("lung_r"), EOrgan::LungR }, { TEXT("liver"), EOrgan::Liver }, { TEXT("eyes"), EOrgan::Eyes }, { TEXT("ears"), EOrgan::Ears } };

			Out.Stature = T.Positive(TEXT("stature_cm"));
			for (const FTable& Row : T.Rows(TEXT("volumes")))
			{
				FBodyVolume& Volume = Out.Volumes.AddDefaulted_GetRef();
				Volume.Center = Row.Vector(TEXT("center"));
				Volume.Size = Row.Vector(TEXT("size"));
				const bool bOrgan = Row.Object->HasField(TEXT("organ"));
				const FString Name = Row.String(bOrgan ? TEXT("organ") : TEXT("region"));
				if (const EOrgan* Organ = bOrgan ? OrganNames.Find(Name) : nullptr)
				{
					Volume.Organ = *Organ;
				}
				else if (const ERegion* Region = bOrgan ? nullptr : RegionNames.Find(Name))
				{
					Volume.Region = *Region;
				}
				else
				{
					T.Errors.Add(FString::Printf(TEXT("%s: unknown body part '%s'"), *Row.Path, *Name));
				}
			}
		}

		void ReadWeapons(const FTable& T, FMedicalTables& Out)
		{
			Out.OneArmRecoilDeg = T.Number(TEXT("one_arm_recoil_deg"));
			Out.OneArmReloadMultiplier = T.Positive(TEXT("one_arm_reload_multiplier"));
			Out.WeaponRangeCm = T.Positive(TEXT("range_cm"));
			for (const FTable& Row : T.Rows(TEXT("weapons")))
			{
				FWeaponSpec& Spec = Out.Weapons.AddDefaulted_GetRef();
				Spec.Name = Row.String(TEXT("name"));
				Spec.Magazine = static_cast<int32>(Row.Positive(TEXT("magazine")));
				Spec.IntervalSec = Row.Positive(TEXT("interval_s"));
				Spec.ReloadSec = Row.Positive(TEXT("reload_s"));
				Spec.bAutomatic = Row.Bool(TEXT("automatic"));
				Spec.bManualAction = Row.Bool(TEXT("manual_action"));
				Spec.bTwoHanded = Row.Bool(TEXT("two_handed"));
				Spec.Kick = Row.Number(TEXT("kick"));
				Spec.Pitch = Row.Positive(TEXT("pitch"));
				const FString Round = Row.String(TEXT("round"));
				if (const FImpactProfile* Impact = Out.ImpactProfiles.Find(FName(*Round)))
				{
					Spec.Impact = *Impact;
					Spec.Impact.bCritical = Row.Bool(TEXT("critical"));
				}
				else
				{
					T.Errors.Add(FString::Printf(TEXT("%s: unknown round '%s'"), *Row.Path, *Round));
				}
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
		ReadAnatomy(LoadTable(Dir, TEXT("anatomy"), OutErrors), Out.Anatomy);
		ReadWeapons(LoadTable(Dir, TEXT("weapons"), OutErrors), Out);
		return OutErrors.IsEmpty();
	}

	TSharedRef<const FMedicalTables> GetMedicalTables()
	{
		static const TSharedRef<const FMedicalTables> Tables = []
		{
			TSharedRef<FMedicalTables> Loaded = MakeShared<FMedicalTables>();
			TArray<FString> Errors;
			if (!LoadMedicalTables(GetMedicalDataDir(), *Loaded, Errors))
			{
				UE_LOG(LogTemp, Fatal, TEXT("Medical tables are invalid:\n%s"), *FString::Join(Errors, TEXT("\n")));
			}
			return Loaded;
		}();
		return Tables;
	}
}
