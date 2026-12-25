#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DevPilot.generated.h"

/**
 * Drives a real client through the normal input path, for automated network tests.
 * -FlatlinePilot=shoot aims at the other player's chest and fires; =strafe runs side to side;
 * =tour (single player) walks through stances, shooting and injury, logs measurements and takes screenshots. Not in shipping builds.
 */
UCLASS()
class UDevPilot : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UDevPilot, STATGROUP_Tickables); }

private:
	double NextShot = 0;
	double NextReport = 0;

	void Tour(class AFlatlineCharacter& Me, APlayerController& Player);
	int32 TourStep = 0;
	double StepStart = 0;
	bool bEntered = false;
};
