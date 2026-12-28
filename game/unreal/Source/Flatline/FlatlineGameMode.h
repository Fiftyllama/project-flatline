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
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	/** The server's password. */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* Player) override;
	/** A player goes: their body or brain stays, and their place is kept for them. False if it should vanish instead. */
	bool LeaveBody(APlayerController& Player);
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

	/** Back into what they left. */
	bool ReturnToBody(APlayerController& Player);
	void AssignSide(AFlatlinePlayerState& Player) const;
	/** Bodies for players who joined after the start. */
	void StepNewcomers();

	/** The places kept for disconnected players of this round, by token. */
	struct FPlace
	{
		uint8 Side = 0, Squad = 0, Job = 0;
		bool bJobChosen = false;
	};
	TMap<FString, FPlace> Places;
	double BeganAt = 0;

	FRoundRules Round;
	double RestartAt = 0;
	double NextRoles = 0;
	double Pool[2] = {};
};
