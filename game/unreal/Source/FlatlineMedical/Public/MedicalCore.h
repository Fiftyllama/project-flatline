#pragma once

#include "CoreMinimal.h"

namespace Flatline::Medical
{
	/** One wound on one body region. Bleeds over time; never removes blood instantly. */
	struct FWound
	{
		FName Region;
		float BleedMlPerMin = 0.f;
		bool bDeep = false;      // needs packing before a dressing holds
		bool bPacked = false;
		bool bDressed = false;

		bool IsBleeding() const { return BleedMlPerMin > 0.f && !bDressed; }
	};

	/** Minimal patient state for U0. Grows into the full v1 physiology (organs, OXY, toxin, chemistry). */
	struct FLATLINEMEDICAL_API FPatientState
	{
		float BloodMl = 5600.f;
		TArray<FWound> Wounds;

		/** Advance the simulation; bleeding drains blood over time. */
		void Tick(float DeltaSeconds);

		/** Apply a dressing. Deep wounds must be packed first; returns false if the dressing cannot hold. */
		bool Dress(int32 WoundIndex);
		bool Pack(int32 WoundIndex);

		float TotalBleedMlPerMin() const;
	};
}
