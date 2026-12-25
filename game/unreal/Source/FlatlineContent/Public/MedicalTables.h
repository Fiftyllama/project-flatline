#pragma once

#include "CoreMinimal.h"
#include "MedicalTypes.h"

namespace Flatline::Content
{
	struct FMedicalTables
	{
		Medical::FMedicalConfig Config;
		TMap<FName, Medical::FImpactProfile> ImpactProfiles; // "A.plain", "B.split", ...
	};

	/** The repo's canonical tables when running from a checkout, otherwise the staged copies. */
	FLATLINECONTENT_API FString GetMedicalDataDir();

	/** Every missing or invalid value is reported in OutErrors and fails the load; nothing is silently defaulted. */
	FLATLINECONTENT_API bool LoadMedicalTables(const FString& Dir, FMedicalTables& Out, TArray<FString>& OutErrors);
}
