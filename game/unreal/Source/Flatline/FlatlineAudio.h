#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Short original sounds synthesised at runtime. No audio assets. */
namespace Flatline::Sounds
{
	enum class ECue : uint8 { ShotPistol, ShotRifle, ShotSmg, ShotMg, Confirm, Struck, Pass, Surface, Dirt, Metal, Step, Case, MagOut, MagIn, BoltBack, BoltForward, Count };

	/** By place in weapons.json. */
	inline ECue ShotOf(int32 Weapon) { return static_cast<ECue>(FMath::Clamp(Weapon, 0, 3)); }

	void Play(UWorld* World, ECue Cue, float Pitch = 1, float Volume = 1);
	void PlayAt(UWorld* World, ECue Cue, const FVector& Location, float Pitch = 1, float Volume = 1);
	/** Someone else's shot: it carries far, loses its edge on the way and arrives after the bullet. */
	void PlayShot(UWorld* World, int32 Weapon, const FVector& Location);
}
