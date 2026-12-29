#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DevPilot.generated.h"

/**
 * Drives a real client through the normal input path, for automated network tests.
 * -FlatlinePilot=shoot aims at the other player's chest and fires; =strafe runs side to side;
 * =medic treats the other player (=idle) through every field care action and logs PASS or FAIL per check;
 * =surgeon does the same for medicines, the operating table and surgery (other player =still);
 * =transplant moves a limbless player's brain into another body, which that player (=nugget) then has to walk;
 * =attack takes the other side's base on the round map and checks the round's course (other player =defend);
 * =crowd is a real client in the load test: runs about in the middle and logs how often it hears about the others;
 * =items checks guns, magazines, loose rounds and searching a body (other player =still);
 * =devices checks turrets and cameras (other player =stored);
 * =slots checks role slots and standing in for the quartermaster (a player on its side =buyer, one on the other =still);
 * =gallery (single player) takes pictures of everything for judging the art, into Saved/Gallery;
 * =menu works the front menu by keys: wrong password, right password by name, leaving, hosting (Tools/net_test.py --menu);
 * =tour (single player) walks through stances, shooting and injury, logs measurements and takes screenshots. Not in shipping builds.
 */
/** One step of a scripted run: Enter once, Hold every frame, Leave when the time is up. */
struct FPilotStep
{
	double Seconds;
	TFunction<void()> Enter;
	TFunction<void()> Hold;
	TFunction<void()> Leave;
};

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

	void RunSteps(TConstArrayView<FPilotStep> Steps);
	void Surgeon(class AFlatlineCharacter& Me, class AFlatlineCharacter& Patient);
	void Medic(class AFlatlineCharacter& Me, class AFlatlineCharacter& Patient);
	void Transplant(class AFlatlineCharacter& Me, class AFlatlineCharacter& Patient);
	void Attack(class AFlatlineCharacter& Me);
	void Defend(class AFlatlineCharacter& Me);
	void Slots(class AFlatlineCharacter& Me);
	/** A squad leader whose mate drops out and comes back; Tools/net_test.py --rejoin ends and starts the mate's game. */
	void Leader(class AFlatlineCharacter& Me);
	void Devices(class AFlatlineCharacter& Me, class AFlatlineCharacter& Body);
	/** A brain that looks for a turret to fire. */
	void Stored(class ABrainView& Brain);
	void Items(class AFlatlineCharacter& Me, class AFlatlineCharacter& Body);
	int32 Kept = 0;
	double Fresh = 0;
	void Crowd(class AFlatlineCharacter& Me);
	struct FHeard { double Stamp = 0; double At = 0; };
	TMap<TWeakObjectPtr<class AFlatlineCharacter>, FHeard> Heard;
	TArray<double> Gaps[4]; // near, middle, far, and the distant one being aimed at
	TWeakObjectPtr<class AFlatlineCharacter> AimedAt;
	int32 CrowdFrames = 0;
	void Check(const TCHAR* What, bool bOk);
	void Menu(class AFlatlineController& Player);
	/** Pictures for judging the art: every gun in hand, soldiers, machines, both maps. */
	void Gallery(class AFlatlineCharacter& Me, APlayerController& Player);
	/** The same for bodies: standing, running, crouched, prone, treating, dragging, carrying, falling, without a leg. */
	void Poses(class AFlatlineCharacter& Me, APlayerController& Player);
	double HeldSince = 0;
	int32 HandsSeen = 0;
	int32 Failures = 0;
	int32 Stock = 0;
	TWeakObjectPtr<class AFlatlineCharacter> Partner; // stays the same body when its player leaves it
	FVector Mark = FVector::ZeroVector;
	double MarkYaw = 0;
	bool bSecondRound = false;
	bool bWasBrain = false;
	TWeakObjectPtr<class AFlatlineCharacter> Donor;
	TWeakObjectPtr<const class APlayerState> Before;
	int32 Enemies0 = 0;
	void Tour(class AFlatlineCharacter& Me, APlayerController& Player);
	int32 TourStep = 0;
	double StepStart = 0;
	bool bEntered = false;
};
