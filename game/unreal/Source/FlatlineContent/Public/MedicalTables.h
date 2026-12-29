#pragma once

#include "CoreMinimal.h"
#include "Anatomy.h"
#include "MedicalTypes.h"

namespace Flatline::Content
{
	struct FWeaponSpec
	{
		FString Name;
		Medical::FImpactProfile Impact;
		FName Item;                 // the gun and its magazine as items
		FName Mag;
		int32 Slot = 0;             // 0 long gun, 1 sidearm
		int32 Magazine = 0;         // what its magazine holds
		double IntervalSec = 0;
		double RangeCm = 0;
		double SpeedCm = 0;         // of the bullet, per second
		int32 TracerEvery = 0;      // every so many shots glow; 0 none
		double ReloadSec = 0;
		bool bAutomatic = false;
		bool bManualAction = false; // the shooter works the action between shots
		bool bTwoHanded = false;
		double Kick = 0;            // visual only
		double Pitch = 1;           // sound
	};

	struct FItemSpec
	{
		FString Name;
		FIntPoint Size = FIntPoint(1, 1);
		int32 Stack = 1;
		FName BloodType; // blood bags only
		FName Drug;      // medicines only
		double Dose = 0; // units per use
		TArray<Medical::EOrgan, TInlineAllocator<2>> Organs; // organs only: the slots it fits
		TOptional<Medical::ERegion> Limb; // limbs only
		/** Part of a body: carries its own damage. */
		bool IsPart() const { return Limb || !Organs.IsEmpty(); }
		int32 Cools = 0; // organ coolers only: how many organs it keeps fresh
		int32 Gun = -1;  // guns only: index in Weapons
		bool bDevice = false; // can be set up: see Devices
		int32 Holds = 0; // magazines only: rounds
		FName Calibre;   // magazines and rounds
		bool IsRounds() const { return !Calibre.IsNone() && Holds == 0; }
		/** For the shelf it is sorted under. */
		bool IsArms() const { return Gun >= 0 || bDevice || !Calibre.IsNone(); }
	};

	/** Order matches the "actions" keys in care.json. */
	enum class ECareAction : uint8 { Pack, Dress, Tourniquet, Release, Splint, SetFracture, Check, Scan, Cpr, Defib, Transfuse, Suture, Medicate, Open, RepairOrgan, Close, RemoveOrgan, ReplaceOrgan, RemoveLimb, AttachLimb, RepairWound, Count };

	/** RepairWound: a wound's index, or this plus a region for body damage that has no wound (a limb put back on, a tourniquet left too long). */
	inline constexpr uint8 OldDamageArg = 100;

	struct FCareSpec
	{
		FString Name;
		FName Item;          // none if bare hands
		bool bAnyBlood = false;
		bool bAnyDrug = false;
		bool bAnyOrgan = false;
		bool bAnyLimb = false;
		bool bConsumes = false;
		int32 Tier = 1;
		double Seconds = 0;
		double TrainedSeconds = 0;
	};

	struct FRoleSpec
	{
		FString Name;
		int32 Tier = 1;
		TArray<TPair<FName, int32>> Kit;
		TArray<FName> Guns;
		bool bSpends = false; // buys from the shared pool
		bool bMap = false;    // sees their squad on the map
		int32 PerSquad = 0;   // slots; all 0: unlimited
		int32 PerSide = 0;
		int32 OnePer = 0;

		/** Whether one more player can take it, given how many others in the side and the squad have it. */
		bool HasRoom(int32 InSide, int32 InSquad, int32 SideSize) const
		{
			const int32 SideSlots = FMath::Max(PerSide, OnePer > 0 ? FMath::DivideAndRoundUp(SideSize, OnePer) : 0);
			return (PerSquad == 0 || InSquad < PerSquad) && (SideSlots == 0 || InSide < SideSlots);
		}
	};

	/** A turret or camera. */
	struct FDeviceSpec
	{
		int32 Weapon = -1; // index in Weapons, or none
		double Health = 0;
		double YawLimit = 0;
		double PitchMin = 0;
		double PitchMax = 0;
		double HeightCm = 0;
		double BaseHeightCm = 0;
		double SetupSec = 0;
	};

	struct FMedicalTables
	{
		Medical::FMedicalConfig Config;
		TMap<FName, Medical::FImpactProfile> ImpactProfiles; // "A.plain", "B.split", ...
		Medical::FAnatomy Anatomy;
		TArray<FWeaponSpec> Weapons;
		double OneArmRecoilDeg = 0;
		double OneArmReloadMultiplier = 1;

		FIntPoint PackGrid = FIntPoint::ZeroValue;
		TMap<FName, FItemSpec> Items;
		/** The item a limb becomes when it comes off, or none. */
		FName LimbItem(Medical::ERegion Limb) const
		{
			for (const auto& Item : Items)
			{
				if (Item.Value.Limb == Limb) return Item.Key;
			}
			return NAME_None;
		}
		FCareSpec Care[static_cast<int32>(ECareAction::Count)];
		double CareReachCm = 0;
		double CareMoveToleranceCm = 0;
		double OneArmCareMultiplier = 1;
		double DestroyedOrganTime = 1; // repair time multiplier
		double FlinchDamage = 0;       // wound from a failed surgical step
		double DragSpeed = 1;
		double CarrySpeed = 1;
		TArray<FRoleSpec> Roles;

		TMap<FName, int32> Prices;  // supply machine, per full stack
		TMap<FName, int32> Printed; // organ printer, per part
		double PrintSeconds = 0;
		int32 BodyPrice = 0;
		double BodySeconds = 0;

		TMap<FName, FDeviceSpec> Devices;
		double FillSec = 0; // per round, into a magazine or out of it
		int32 SquadSize = 0;
		double IdleSeconds = 0;

		FString Sides[2];
		double HoldSeconds = 0;
		double ZoneRadiusCm = 0;
		double RestartSeconds = 0;
		double FreeJoinSeconds = 0;
		double RejoinGraceSeconds = 0;
		FVector2D MapCm = FVector2D(1, 1);
		double PointSeconds = 0;       // to take a resource point
		double PointRadiusCm = 0;
		double StartPoints = 0;        // in each side's pool
		double BaseIncomePerMin = 0;   // without holding anything
		double PointIncomePerMin = 0;  // for each resource point held
	};

	/** The repo's canonical tables when running from a checkout, otherwise the staged copies. */
	FLATLINECONTENT_API FString GetMedicalDataDir();

	/** Every missing or invalid value is reported in OutErrors and fails the load; nothing is silently defaulted. */
	FLATLINECONTENT_API bool LoadMedicalTables(const FString& Dir, FMedicalTables& Out, TArray<FString>& OutErrors);

	/** The game's shared copy, loaded on first use. Invalid tables are fatal. */
	FLATLINECONTENT_API TSharedRef<const FMedicalTables> GetMedicalTables();

	/** Live tuning: replaces the shared copy. On any error, or if something in use was removed, the old tables stay. */
	FLATLINECONTENT_API bool ReloadMedicalTables(const FString& Dir, TArray<FString>& OutErrors);
}
