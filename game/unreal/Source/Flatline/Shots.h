#pragma once

#include "CoreMinimal.h"
#include "MedicalTables.h"

class AFlatlineCharacter;

/** What a bullet does, whoever or whatever fires it. */
namespace Flatline::Shots
{
	struct FShot
	{
		FVector End;
		bool bSurface = false;
		AFlatlineCharacter* Victim = nullptr;
	};

	/** Server only: rewinds everyone to what the shooter saw, finds the first thing in the way and hurts it. */
	FShot Resolve(AActor& Shooter, const Content::FWeaponSpec& Spec, const FVector& Origin, const FVector& Direction, double SeenTime);
	/** Everyone's machine: sound, suppression and mark. bOwn: this player fired it and has heard it already. */
	void Show(UWorld& World, int32 Weapon, const FVector& Start, const FVector& End, bool bSurface, const AFlatlineCharacter* Victim, bool bOwn, const FVector& Muzzle);
	/** Client: server time of the body nearest to the line of fire, as shown here. */
	double SeenTime(const UWorld& World, const AActor* Self, const FVector& Origin, const FVector& Direction);
}
