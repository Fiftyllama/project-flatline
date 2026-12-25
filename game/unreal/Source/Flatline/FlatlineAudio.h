#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Short original sounds synthesised at runtime, carried over from the Godot build. No audio assets. */
namespace Flatline::Sounds
{
	enum class ECue : uint8 { Shot, Snap, Tail, Confirm, Struck, Pass, Surface, Step, Count };

	void Play(UWorld* World, ECue Cue, float Pitch = 1, float Volume = 1);
	void PlayAt(UWorld* World, ECue Cue, const FVector& Location, float Pitch = 1, float Volume = 1);
}
