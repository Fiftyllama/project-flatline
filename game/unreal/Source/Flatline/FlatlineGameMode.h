#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Round.h"
#include "FlatlineGameMode.generated.h"

/**
 * Builds the level's fixtures from tagged target points. A map with "Base" points is played as a round between two sides;
 * any other is the training range, with a casualty at every "Casualty" point ("Patrol" makes it walk).
 */
UCLASS()
class FLATLINE_API AFlatlineGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFlatlineGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	/** Takes points from a side's pool, or refuses if there are not enough. */
	bool Spend(uint8 Side, int32 Price);
	/** Whether a slot of this role is free for this player. Always, on the training range. */
	bool HasRoleSlot(const AFlatlinePlayerState& Player, int32 Wanted) const;
	/** Makes this player the interim quartermaster, if the side needs one. */
	void StandIn(AFlatlinePlayerState& Player);
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

private:
	bool IsRoundMap() const;
	void SpawnCasualties();
	/** Each main base has a turret and a camera of its own. */
	void SpawnDefences();
	void StepRound(float DeltaSeconds);
	void NewRound();
	void StepRoles();
	void JoinSquad(AFlatlinePlayerState& Player) const;

	FRoundRules Round;
	double RestartAt = 0;
	double NextRoles = 0;
	double Pool[2] = {};
};
