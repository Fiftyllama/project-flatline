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
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

private:
	bool IsRoundMap() const;
	void SpawnCasualties();
	void StepRound(float DeltaSeconds);
	void NewRound();

	FRoundRules Round;
	double RestartAt = 0;
	double Pool[2] = {};
};
