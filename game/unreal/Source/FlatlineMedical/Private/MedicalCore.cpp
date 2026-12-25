#include "MedicalCore.h"

namespace Flatline::Medical
{
	void FPatientState::Tick(float DeltaSeconds)
	{
		const float LossMl = TotalBleedMlPerMin() * (DeltaSeconds / 60.f);
		BloodMl = FMath::Max(0.f, BloodMl - LossMl);
	}

	float FPatientState::TotalBleedMlPerMin() const
	{
		float Total = 0.f;
		for (const FWound& W : Wounds)
		{
			if (W.IsBleeding())
			{
				Total += W.BleedMlPerMin;
			}
		}
		return Total;
	}

	bool FPatientState::Pack(int32 WoundIndex)
	{
		if (!Wounds.IsValidIndex(WoundIndex)) return false;
		Wounds[WoundIndex].bPacked = true;
		return true;
	}

	bool FPatientState::Dress(int32 WoundIndex)
	{
		if (!Wounds.IsValidIndex(WoundIndex)) return false;
		FWound& W = Wounds[WoundIndex];
		if (W.bDeep && !W.bPacked) return false;
		W.bDressed = true;
		return true;
	}
}
