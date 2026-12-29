#include "MedicalTables.h"

#include "Algo/Find.h"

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
			C.LegSlowdown = T.Number(TEXT("leg_slowdown"));
			C.FractureWalkDamagePerSec = T.Number(TEXT("fracture_walk_damage_s"));
			C.BloodBagMl = T.Positive(TEXT("iv_blood_restore_ml"));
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
				const TCHAR* Kinds[] = { TEXT("region"), TEXT("organ"), TEXT("bone"), TEXT("artery") };
				const TCHAR** Kind = Algo::FindByPredicate(Kinds, [&](const TCHAR* Key) { return Row.Object->HasField(Key); });
				const FString Name = Row.String(Kind ? *Kind : Kinds[0]);
				const int32 Which = Kind ? static_cast<int32>(Kind - Kinds) : 0;
				const EOrgan* Organ = Which == 1 ? OrganNames.Find(Name) : nullptr;
				const ERegion* Region = Which == 1 ? nullptr : RegionNames.Find(Name);
				if (!Organ && !Region)
				{
					T.Errors.Add(FString::Printf(TEXT("%s: unknown body part '%s'"), *Row.Path, *Name));
				}
				else if (Organ) Volume.Organ = *Organ;
				else if (Which == 0) Volume.Region = *Region;
				else if (Which == 2) Volume.Bone = *Region;
				else Volume.Artery = *Region;
			}
		}

		void ReadWeapons(const FTable& T, FMedicalTables& Out)
		{
			Out.OneArmRecoilDeg = T.Number(TEXT("one_arm_recoil_deg"));
			Out.FillSec = T.Positive(TEXT("fill_s"));
			Out.OneArmReloadMultiplier = T.Positive(TEXT("one_arm_reload_multiplier"));
			for (const FTable& Row : T.Rows(TEXT("weapons")))
			{
				FWeaponSpec& Spec = Out.Weapons.AddDefaulted_GetRef();
				Spec.Name = Row.String(TEXT("name"));
				Spec.Item = FName(*Row.String(TEXT("item")));
				Spec.Mag = FName(*Row.String(TEXT("mag")));
				Spec.Slot = Row.String(TEXT("slot")) == TEXT("sidearm") ? 1 : 0;
				Spec.RangeCm = Row.Positive(TEXT("range_cm"));
				Spec.SpeedCm = Row.Positive(TEXT("speed_ms")) * 100;
				Spec.TracerEvery = FMath::RoundToInt32(Row.Number(TEXT("tracer_every")));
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

	namespace
	{
		void ReadPain(const FTable& T, FMedicalConfig& C)
		{
			C.PainPerBrute = T.Number(TEXT("per_brute"));
			C.PainPerBurn = T.Number(TEXT("per_burn"));
			C.PainPerToxin = T.Number(TEXT("per_toxin"));
			C.PainOtherShare = T.Number(TEXT("other_share"));
			C.PainSettledFactor = T.Number(TEXT("settled_factor"));
			C.PainSettleSec = T.Positive(TEXT("settle_min")) * 60;
			C.PainDressedFactor = T.Number(TEXT("dressed_factor"));
			C.PainFracture = T.Number(TEXT("fracture"));
			C.PainSplintedFactor = T.Number(TEXT("splinted_factor"));
			C.PainRisePerSec = T.Positive(TEXT("rise_per_s"));
			C.PainFallPerSec = T.Positive(TEXT("fall_per_s"));
			for (const FTable& Row : T.Rows(TEXT("tiers")))
			{
				FPainTier Tier;
				Tier.Name = Row.String(TEXT("name"));
				Tier.At = Row.Number(TEXT("at"));
				Tier.Speed = Row.Positive(TEXT("speed"));
				Tier.Handling = Row.Positive(TEXT("handling"));
				Tier.ShakeDeg = Row.Number(TEXT("shake_deg"));
				Tier.Vignette = Row.Number(TEXT("vignette"));
				Tier.MinStance = static_cast<int32>(Row.Number(TEXT("min_stance")));
				Tier.bCollapse = Row.Bool(TEXT("collapse"));
				if (C.PainTiers.IsEmpty() ? Tier.At != 0 : Tier.At <= C.PainTiers.Last().At)
				{
					T.Errors.Add(Row.Path + TEXT(".at: tiers must start at 0 and ascend"));
				}
				C.PainTiers.Add(MoveTemp(Tier));
			}
		}

		void ReadDrugs(const FTable& T, FMedicalConfig& C)
		{
			if (!T.Object)
			{
				return;
			}
			for (const auto& Pair : T.Object->Values)
			{
				const FString Key(*Pair.Key);
				const FTable Row = T.Child(*Key);
				FDrugRules& Drug = C.Drugs.Add(FName(*Key));
				Drug.Name = Row.String(TEXT("name"));
				Drug.Tier = static_cast<int32>(Row.Positive(TEXT("tier")));
				Drug.WearsOffPerMin = Row.Positive(TEXT("wears_off_per_min"));
				Drug.OverdoseAt = Row.Positive(TEXT("overdose_at"));
				Drug.CriticalAt = Row.Positive(TEXT("critical_at"));
				Drug.PainRelief = Row.Number(TEXT("pain_relief"));
				Drug.SedatesAt = Row.Number(TEXT("sedates_at"));
				Drug.ToxPerMin = Row.Number(TEXT("tox_per_min"));
				Drug.OxyPerSec = Row.Number(TEXT("oxy_per_s"));
				Drug.PurgePerMin = Row.Number(TEXT("purge_per_min"));
				Drug.OverdoseToxPerMin = Row.Number(TEXT("overdose_tox_per_min"));
				Drug.OverdoseOxyPerSec = Row.Number(TEXT("overdose_oxy_per_s"));
				Drug.CriticalToxPerMin = Row.Number(TEXT("critical_tox_per_min"));
				Drug.CriticalOxyPerSec = Row.Number(TEXT("critical_oxy_per_s"));
				if (Drug.CriticalAt < Drug.OverdoseAt)
				{
					T.Errors.Add(Row.Path + TEXT(".critical_at: must not be below overdose_at"));
				}
			}
		}

		void ReadItems(const FTable& T, FMedicalTables& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* Grid = nullptr;
			if (T.Object && (!T.Object->TryGetArrayField(TEXT("grid"), Grid) || Grid->Num() != 2 || !(*Grid)[0]->TryGetNumber(Out.PackGrid.X) || !(*Grid)[1]->TryGetNumber(Out.PackGrid.Y)))
			{
				T.Errors.Add(T.Path + TEXT(".grid: expected [width, height]"));
			}
			const FTable Items = T.Child(TEXT("items"));
			if (!Items.Object)
			{
				return;
			}
			for (const auto& Pair : Items.Object->Values)
			{
				const FString Key(*Pair.Key);
				const FTable Row = Items.Child(*Key);
				FItemSpec& Spec = Out.Items.Add(FName(*Key));
				Spec.Name = Row.String(TEXT("name"));
				Spec.Stack = static_cast<int32>(Row.Positive(TEXT("stack")));
				const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
				if (Row.Object && (!Row.Object->TryGetArrayField(TEXT("size"), Size) || Size->Num() != 2 || !(*Size)[0]->TryGetNumber(Spec.Size.X) || !(*Size)[1]->TryGetNumber(Spec.Size.Y)))
				{
					T.Errors.Add(Row.Path + TEXT(".size: expected [width, height]"));
				}
				FString Drug;
				if (Row.Object && Row.Object->TryGetStringField(TEXT("drug"), Drug))
				{
					Spec.Drug = FName(*Drug);
					Spec.Dose = Row.Positive(TEXT("dose"));
					if (!Out.Config.Drugs.Contains(Spec.Drug))
					{
						T.Errors.Add(Row.Path + TEXT(".drug: unknown medicine"));
					}
				}
				FString Organ;
				if (Row.Object && Row.Object->TryGetStringField(TEXT("organ"), Organ))
				{
					using Medical::EOrgan;
					if (Organ == TEXT("brain")) Spec.Organs = { EOrgan::Brain };
					else if (Organ == TEXT("heart")) Spec.Organs = { EOrgan::Heart };
					else if (Organ == TEXT("lung")) Spec.Organs = { EOrgan::LungL, EOrgan::LungR };
					else if (Organ == TEXT("liver")) Spec.Organs = { EOrgan::Liver };
					else if (Organ == TEXT("eyes")) Spec.Organs = { EOrgan::Eyes };
					else if (Organ == TEXT("ears")) Spec.Organs = { EOrgan::Ears };
					else T.Errors.Add(Row.Path + TEXT(".organ: unknown organ"));
				}
				FString Limb;
				if (Row.Object && Row.Object->TryGetStringField(TEXT("limb"), Limb))
				{
					using Medical::ERegion;
					if (Limb == TEXT("arm_l")) Spec.Limb = ERegion::ArmL;
					else if (Limb == TEXT("arm_r")) Spec.Limb = ERegion::ArmR;
					else if (Limb == TEXT("leg_l")) Spec.Limb = ERegion::LegL;
					else if (Limb == TEXT("leg_r")) Spec.Limb = ERegion::LegR;
					else T.Errors.Add(Row.Path + TEXT(".limb: unknown limb"));
				}
				if (Row.Object && Row.Object->HasField(TEXT("holds")))
				{
					Spec.Holds = static_cast<int32>(Row.Positive(TEXT("holds")));
				}
				FString Calibre;
				if (Row.Object && Row.Object->TryGetStringField(TEXT("calibre"), Calibre))
				{
					Spec.Calibre = FName(*Calibre);
				}
				if (Row.Object && Row.Object->HasField(TEXT("cools")))
				{
					Spec.Cools = static_cast<int32>(Row.Positive(TEXT("cools")));
				}
				if ((Spec.Cools > 0 || Spec.IsPart()) && Spec.Stack != 1)
				{
					T.Errors.Add(Row.Path + TEXT(".stack: body parts and coolers do not stack"));
				}
				FString Blood;
				if (Row.Object && Row.Object->TryGetStringField(TEXT("blood_type"), Blood))
				{
					Spec.BloodType = FName(*Blood);
					if (!Out.Config.BloodCompatibility.Contains(Spec.BloodType))
					{
						T.Errors.Add(Row.Path + TEXT(".blood_type: unknown type"));
					}
				}
			}
		}

		void ReadCare(const FTable& T, FMedicalTables& Out)
		{
			for (const Medical::ERegion Limb : { Medical::ERegion::ArmL, Medical::ERegion::ArmR, Medical::ERegion::LegL, Medical::ERegion::LegR })
			{
				if (Out.LimbItem(Limb).IsNone())
				{
					T.Errors.Add(TEXT("items: every limb needs an item"));
				}
			}
			Out.CareReachCm = T.Positive(TEXT("reach_cm"));
			Out.CareMoveToleranceCm = T.Positive(TEXT("move_tolerance_cm"));
			const FTable Surgery = T.Child(TEXT("surgery"));
			Out.Config.SurgeryReliefNeeded = Surgery.Positive(TEXT("relief_needed"));
			Out.Config.SurgeryPain = Surgery.Number(TEXT("cutting_pain"));
			Out.Config.IncisionPain = Surgery.Number(TEXT("incision_pain"));
			Out.Config.IncisionFlowMlMin = Surgery.Number(TEXT("incision_flow_ml_min"));
			Out.Config.SurgeryFlinchChance = Surgery.Number(TEXT("flinch_chance"));
			Out.FlinchDamage = Surgery.Number(TEXT("flinch_damage"));
			Out.DestroyedOrganTime = Surgery.Positive(TEXT("destroyed_organ_time"));
			Out.DragSpeed = T.Positive(TEXT("drag_speed"));
			Out.CarrySpeed = T.Positive(TEXT("carry_speed"));
			Out.OneArmCareMultiplier = T.Positive(TEXT("one_arm_multiplier"));
			const TCHAR* Keys[] = { TEXT("pack"), TEXT("dress"), TEXT("tourniquet"), TEXT("release"), TEXT("splint"), TEXT("set_fracture"),
				TEXT("check"), TEXT("scan"), TEXT("cpr"), TEXT("defib"), TEXT("transfuse"), TEXT("suture"),
				TEXT("medicate"), TEXT("open"), TEXT("repair_organ"), TEXT("close"),
				TEXT("remove_organ"), TEXT("replace_organ"), TEXT("remove_limb"), TEXT("attach_limb"), TEXT("repair_wound") };
			static_assert(UE_ARRAY_COUNT(Keys) == static_cast<int32>(ECareAction::Count));
			const FTable Actions = T.Child(TEXT("actions"));
			for (int32 i = 0; i < UE_ARRAY_COUNT(Keys); ++i)
			{
				const FTable Row = Actions.Child(Keys[i]);
				FCareSpec& Spec = Out.Care[i];
				Spec.Name = Row.String(TEXT("name"));
				Spec.bConsumes = Row.Bool(TEXT("consumes"));
				Spec.Tier = static_cast<int32>(Row.Positive(TEXT("tier")));
				Spec.Seconds = Row.Positive(TEXT("seconds"));
				Spec.TrainedSeconds = Row.Positive(TEXT("trained_seconds"));
				const FString Item = Row.String(TEXT("item"));
				Spec.bAnyBlood = Item == TEXT("*blood");
				Spec.bAnyDrug = Item == TEXT("*drug");
				Spec.bAnyOrgan = Item == TEXT("*organ");
				Spec.bAnyLimb = Item == TEXT("*limb");
				if (!Item.IsEmpty() && !Spec.bAnyBlood && !Spec.bAnyDrug && !Spec.bAnyOrgan && !Spec.bAnyLimb)
				{
					Spec.Item = FName(*Item);
					if (!Out.Items.Contains(Spec.Item))
					{
						T.Errors.Add(FString::Printf(TEXT("%s: unknown item '%s'"), *Row.Path, *Item));
					}
				}
			}
		}

		void ReadRoles(const FTable& T, FMedicalTables& Out)
		{
			Out.SquadSize = static_cast<int32>(T.Positive(TEXT("squad_size")));
			Out.IdleSeconds = T.Positive(TEXT("idle_seconds"));
			for (const FTable& Row : T.Rows(TEXT("roles")))
			{
				FRoleSpec& Role = Out.Roles.AddDefaulted_GetRef();
				Role.Name = Row.String(TEXT("name"));
				Row.Object && Row.Object->TryGetBoolField(TEXT("spends"), Role.bSpends);
				Row.Object && Row.Object->TryGetBoolField(TEXT("map"), Role.bMap);
				if (Row.Object)
				{
					Row.Object->TryGetNumberField(TEXT("per_squad"), Role.PerSquad);
					Row.Object->TryGetNumberField(TEXT("per_side"), Role.PerSide);
					Row.Object->TryGetNumberField(TEXT("one_per"), Role.OnePer);
				}
				Role.Tier = static_cast<int32>(Row.Positive(TEXT("tier")));
				TArray<FString> Guns;
				if (Row.Object && Row.Object->TryGetStringArrayField(TEXT("guns"), Guns))
				{
					for (const FString& Gun : Guns)
					{
						const FItemSpec* Known = Out.Items.Find(FName(*Gun));
						if (!Known || Known->Gun < 0)
						{
							T.Errors.Add(FString::Printf(TEXT("%s: '%s' is not a gun"), *Row.Path, *Gun));
							continue;
						}
						Role.Guns.Add(FName(*Gun));
					}
				}
				const FTable Kit = Row.Child(TEXT("kit"));
				if (!Kit.Object)
				{
					continue;
				}
				for (const auto& Pair : Kit.Object->Values)
				{
					const FString Key(*Pair.Key);
					if (!Out.Items.Contains(FName(*Key)))
					{
						T.Errors.Add(FString::Printf(TEXT("%s: unknown item '%s'"), *Kit.Path, *Key));
					}
					Role.Kit.Emplace(FName(*Key), static_cast<int32>(Kit.Positive(*Key)));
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
		const FTable Anatomical = LoadTable(Dir, TEXT("organs"), OutErrors);
		C.BoneBreaksAt = Anatomical.Child(TEXT("bone")).Positive(TEXT("breaks_at"));
		C.OrganDecayPerMin = Anatomical.Child(TEXT("decay")).Number(TEXT("points_per_min"));
		C.BrainRepairPerMin = Anatomical.Child(TEXT("brain_storage")).Positive(TEXT("repair_points_per_min"));
		const FTable Limbs = Anatomical.Child(TEXT("limb"));
		C.LimbSeversAt = Limbs.Positive(TEXT("severs_at"));
		C.StumpDamage = Limbs.Number(TEXT("stump_damage"));
		C.StumpFlowMlMin = Limbs.Number(TEXT("stump_flow_ml_min"));
		C.ArteryFlowMlMin = Anatomical.Child(TEXT("artery")).Number(TEXT("extra_flow_ml_min"));
		ReadOrgans(Anatomical.Child(TEXT("organs")), Physiology.Child(TEXT("tox_organ_rates")), C);

		const FTable Window = LoadTable(Dir, TEXT("revive_rules"), OutErrors).Child(TEXT("window_rules"));
		C.WindowSec = Window.Positive(TEXT("length_min")) * 60.0;
		C.CprExtensionSec = Window.Number(TEXT("cpr_extension_min")) * 60.0;
		C.WindowTreatedFactor = Window.Number(TEXT("hold_factor_active_treatment"));

		ReadWoundTiers(LoadTable(Dir, TEXT("wounds"), OutErrors).Child(TEXT("wound_tiers")), C);
		ReadBlood(LoadTable(Dir, TEXT("blood_types"), OutErrors), C);
		ReadImpactProfiles(LoadTable(Dir, TEXT("impact_profiles"), OutErrors), Out.ImpactProfiles);
		ReadAnatomy(LoadTable(Dir, TEXT("anatomy"), OutErrors), Out.Anatomy);
		ReadWeapons(LoadTable(Dir, TEXT("weapons"), OutErrors), Out);
		ReadPain(LoadTable(Dir, TEXT("pain"), OutErrors), C);
		ReadDrugs(LoadTable(Dir, TEXT("drugs"), OutErrors).Child(TEXT("medicines")), C);
		ReadItems(LoadTable(Dir, TEXT("items"), OutErrors), Out);
		for (int32 i = 0; i < Out.Weapons.Num(); ++i)
		{
			FWeaponSpec& Weapon = Out.Weapons[i];
			FItemSpec* Gun = Out.Items.Find(Weapon.Item);
			const FItemSpec* Mag = Out.Items.Find(Weapon.Mag);
			if (!Gun || !Mag || Mag->Holds == 0 || Mag->Calibre.IsNone())
			{
				OutErrors.Add(FString::Printf(TEXT("weapons: %s needs an item and a magazine from items.json"), *Weapon.Name));
				continue;
			}
			Gun->Gun = i;
			Weapon.Magazine = Mag->Holds;
		}
		const FTable Devices = LoadTable(Dir, TEXT("devices"), OutErrors).Child(TEXT("devices"));
		if (Devices.Object)
		{
			for (const auto& Pair : Devices.Object->Values)
			{
				const FString Key(*Pair.Key);
				const FTable Row = Devices.Child(*Key);
				FDeviceSpec& Device = Out.Devices.Add(FName(*Key));
				const FString Weapon = Row.String(TEXT("weapon"));
				FItemSpec* Item = Out.Items.Find(FName(*Key));
				const FItemSpec* Gun = Weapon.IsEmpty() ? nullptr : Out.Items.Find(FName(*Weapon));
				if (!Item || (!Weapon.IsEmpty() && (!Gun || Gun->Gun < 0)))
				{
					OutErrors.Add(FString::Printf(TEXT("devices: %s needs an item of that name and a known weapon"), *Key));
					continue;
				}
				Item->bDevice = true;
				Device.Weapon = Gun ? Gun->Gun : -1;
				Device.Health = Row.Positive(TEXT("health"));
				Device.YawLimit = Row.Positive(TEXT("yaw_limit"));
				Device.PitchMin = Row.Number(TEXT("pitch_min"));
				Device.PitchMax = Row.Number(TEXT("pitch_max"));
				Device.HeightCm = Row.Positive(TEXT("height_cm"));
				Device.BaseHeightCm = Row.Positive(TEXT("base_height_cm"));
				Device.SetupSec = Row.Positive(TEXT("setup_s"));
			}
		}
		ReadCare(LoadTable(Dir, TEXT("care"), OutErrors), Out);
		ReadRoles(LoadTable(Dir, TEXT("roles"), OutErrors), Out);

		const FTable Market = LoadTable(Dir, TEXT("supply"), OutErrors);
		auto ReadPrices = [&](const TCHAR* Key, TMap<FName, int32>& Prices, bool bParts)
		{
			const FTable List = Market.Child(Key);
			if (!List.Object)
			{
				return;
			}
			for (const auto& Pair : List.Object->Values)
			{
				const FString Name(*Pair.Key);
				const FItemSpec* Item = Out.Items.Find(FName(*Name));
				if (!Item || Item->IsPart() != bParts || Item->Organs.Contains(Medical::EOrgan::Brain))
				{
					OutErrors.Add(FString::Printf(TEXT("supply.%s: '%s' cannot be sold here"), Key, *Name));
				}
				Prices.Add(FName(*Name), static_cast<int32>(List.Positive(*Name)));
			}
		};
		ReadPrices(TEXT("items"), Out.Prices, false);
		ReadPrices(TEXT("printed"), Out.Printed, true);
		Out.PrintSeconds = Market.Positive(TEXT("print_seconds"));
		Out.BodyPrice = static_cast<int32>(Market.Positive(TEXT("body_price")));
		Out.BodySeconds = Market.Positive(TEXT("body_seconds"));

		const FTable Round = LoadTable(Dir, TEXT("round"), OutErrors);
		Out.HoldSeconds = Round.Positive(TEXT("hold_seconds"));
		Out.ZoneRadiusCm = Round.Positive(TEXT("zone_radius_cm"));
		Out.RestartSeconds = Round.Positive(TEXT("restart_seconds"));
		Out.FreeJoinSeconds = Round.Positive(TEXT("free_join_seconds"));
		Out.RejoinGraceSeconds = Round.Positive(TEXT("rejoin_grace_seconds"));
		const TArray<TSharedPtr<FJsonValue>>* MapSize = nullptr;
		if (!Round.Object || !Round.Object->TryGetArrayField(TEXT("map_cm"), MapSize) || MapSize->Num() != 2 || !(*MapSize)[0]->TryGetNumber(Out.MapCm.X) || !(*MapSize)[1]->TryGetNumber(Out.MapCm.Y) || Out.MapCm.GetMin() <= 0)
		{
			OutErrors.Add(TEXT("round.map_cm: expected [length, width]"));
		}
		const FTable Supply = Round.Child(TEXT("supply"));
		Out.PointSeconds = Supply.Positive(TEXT("capture_seconds"));
		Out.PointRadiusCm = Supply.Positive(TEXT("radius_cm"));
		Out.StartPoints = Supply.Number(TEXT("start"));
		Out.BaseIncomePerMin = Supply.Number(TEXT("base_per_min"));
		Out.PointIncomePerMin = Supply.Number(TEXT("point_per_min"));
		const TArray<TSharedPtr<FJsonValue>>* Sides = nullptr;
		if (!Round.Object || !Round.Object->TryGetArrayField(TEXT("sides"), Sides) || Sides->Num() != 2 || !(*Sides)[0]->TryGetString(Out.Sides[0]) || !(*Sides)[1]->TryGetString(Out.Sides[1]))
		{
			OutErrors.Add(TEXT("round.sides: expected two names"));
		}
		return OutErrors.IsEmpty();
	}

	namespace
	{
		TSharedPtr<const FMedicalTables> Shared; // game thread only
	}

	TSharedRef<const FMedicalTables> GetMedicalTables()
	{
		if (!Shared)
		{
			TSharedRef<FMedicalTables> Loaded = MakeShared<FMedicalTables>();
			TArray<FString> Errors;
			if (!LoadMedicalTables(GetMedicalDataDir(), *Loaded, Errors))
			{
				UE_LOG(LogTemp, Fatal, TEXT("Medical tables are invalid:\n%s"), *FString::Join(Errors, TEXT("\n")));
			}
			Shared = Loaded;
		}
		return Shared.ToSharedRef();
	}

	bool ReloadMedicalTables(const FString& Dir, TArray<FString>& OutErrors)
	{
		const TSharedRef<const FMedicalTables> Old = GetMedicalTables();
		TSharedRef<FMedicalTables> Loaded = MakeShared<FMedicalTables>();
		if (!LoadMedicalTables(Dir, *Loaded, OutErrors))
		{
			return false;
		}
		for (const auto& Item : Old->Items)
		{
			if (!Loaded->Items.Contains(Item.Key))
			{
				OutErrors.Add(FString::Printf(TEXT("item '%s' was removed; restart instead"), *Item.Key.ToString()));
			}
		}
		if (Loaded->Weapons.Num() != Old->Weapons.Num() || Loaded->Roles.Num() < Old->Roles.Num())
		{
			OutErrors.Add(TEXT("weapons or roles were added or removed; restart instead"));
		}
		if (!OutErrors.IsEmpty())
		{
			return false;
		}
		Shared = Loaded;
		return true;
	}
}
