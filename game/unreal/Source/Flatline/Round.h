#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Round.generated.h"

/** Sides are 1 and 2; 0 is nobody's (training range). Arrays here are indexed by side - 1. */
UENUM()
enum class ERoundEnd : uint8 { None, BaseTaken, Collapse };

/** How a round is won, independent of the world it is played in. */
struct FLATLINE_API FRoundRules
{
	double Held[2] = {};     // seconds attackers have held each side's base
	bool bContested[2] = {};
	bool bBegan = false;     // both sides have had someone conscious
	uint8 Winner = 0;        // 3: both sides collapsed at once
	ERoundEnd Why = ERoundEnd::None;

	/** Attackers and Defenders: conscious soldiers in each base's zone. Conscious: everyone conscious on each side. */
	void Step(double Dt, double HoldSeconds, const int32 (&Attackers)[2], const int32 (&Defenders)[2], const int32 (&Conscious)[2]);
};

UCLASS()
class FLATLINE_API AFlatlinePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UPROPERTY(Replicated) uint8 Side = 0;
	/** 0 without a player or on the training range. */
	static uint8 SideOf(const APlayerState* Player);
};

UCLASS()
class FLATLINE_API AFlatlineGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** This map has two bases, so it is played as a round. */
	UPROPERTY(Replicated) bool bRound = false;
	UPROPERTY(Replicated) bool bBegan = false;
	UPROPERTY(Replicated) uint8 Held[2] = {};
	UPROPERTY(Replicated) uint8 Contested[2] = {}; // 0 or 1; reflected bool arrays are not allowed
	UPROPERTY(Replicated) uint8 Winner = 0;
	UPROPERTY(Replicated) ERoundEnd Why = ERoundEnd::None;
	UPROPERTY(Replicated) uint8 RestartIn = 0;
};

/** The ground attackers must hold inside a base. */
UCLASS()
class FLATLINE_API ABaseZone : public AActor
{
	GENERATED_BODY()

public:
	ABaseZone();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool Contains(const FVector& Feet) const;
	/** This side's zone, or null. */
	static ABaseZone* Find(const UWorld& World, uint8 Side);

	UPROPERTY(Replicated) uint8 Side = 0;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Disc;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Pole;
};

namespace Flatline
{
	/** Uniform colour, dull enough not to be mistaken for blood or a splint. */
	FLATLINE_API FLinearColor SideColor(uint8 Side);
	FLATLINE_API FString SideName(uint8 Side);
}
