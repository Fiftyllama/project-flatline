// Written by Art/models.py. Do not edit.
#pragma once

#include "CoreMinimal.h"

/** Points on each gun model, in cm from its grip; x is along the barrel. In the order of weapons.json. */
struct FGunPoints
{
	const TCHAR* Name;
	float Sight, BoltRun, Ahead;
	FVector Muzzle, Eject, Mag, Left, Right;
};

inline const FGunPoints GunPoints[] = {
	{ TEXT("pistol"), 5.0f, 3.6f, 0.0f, FVector(15.6, 0, 2.6), FVector(4, 1.6, 3.8), FVector(-2.2, 0, -6), FVector(1, -2.4, -6), FVector(-1.6, 0, -4.4) },
	{ TEXT("rifle"), 6.0f, 9.5f, 0.0f, FVector(69.5, 0, 2.2), FVector(8, 2, 3), FVector(10, 0, -4), FVector(27, 0, -3.4), FVector(-4.5, 0, -4.5) },
	{ TEXT("smg"), 6.3f, 5.5f, 0.0f, FVector(34.6, 0, 2.2), FVector(6, 2.2, 3.2), FVector(13.3, 0, -4), FVector(22, -0.5, -0.6), FVector(-2.4, 0, -4.6) },
	{ TEXT("mg"), 8.3f, 6.0f, 9.0f, FVector(66.6, 0, 1.8), FVector(4, 3.2, 2), FVector(4.5, -4, -2.5), FVector(17, -1, -3.6), FVector(-4.8, 0, -5) },
};
