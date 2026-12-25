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
		int32 Magazine = 0;
		double IntervalSec = 0;
		double ReloadSec = 0;
		bool bAutomatic = false;
		bool bManualAction = false; // the shooter works the action between shots
		bool bTwoHanded = false;
		double Kick = 0;            // visual only
		double Pitch = 1;           // sound
	};

	struct FMedicalTables
	{
		Medical::FMedicalConfig Config;
		TMap<FName, Medical::FImpactProfile> ImpactProfiles; // "A.plain", "B.split", ...
		Medical::FAnatomy Anatomy;
		TArray<FWeaponSpec> Weapons;
		double OneArmRecoilDeg = 0;
		double OneArmReloadMultiplier = 1;
		double WeaponRangeCm = 0;
	};

	/** The repo's canonical tables when running from a checkout, otherwise the staged copies. */
	FLATLINECONTENT_API FString GetMedicalDataDir();

	/** Every missing or invalid value is reported in OutErrors and fails the load; nothing is silently defaulted. */
	FLATLINECONTENT_API bool LoadMedicalTables(const FString& Dir, FMedicalTables& Out, TArray<FString>& OutErrors);

	/** The game's shared copy, loaded on first use. Invalid tables are fatal. */
	FLATLINECONTENT_API TSharedRef<const FMedicalTables> GetMedicalTables();
}
