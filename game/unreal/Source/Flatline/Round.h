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

/** Who holds a resource point. It stays with a side until the other one takes it. */
struct FLATLINE_API FPointRules
{
	uint8 Side = 0;
	uint8 Taker = 0;     // whose time Held is
	double Held = 0;
	bool bContested = false;

	/** Present: conscious soldiers of each side in the zone. */
	void Step(double Dt, double CaptureSeconds, const int32 (&Present)[2]);
};

UCLASS()
class FLATLINE_API AFlatlinePlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AFlatlinePlayerState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Turrets and cameras. */
	UPROPERTY() TObjectPtr<class UOperatorComponent> Operator;
	UPROPERTY(Replicated) uint8 Side = 0;
	/** Their side's shared pool. Only sent to its own members: the enemy's is not known. */
	UPROPERTY(Replicated) uint16 Pool = 0;
	UPROPERTY(Replicated) uint16 IncomePerMin = 0;
	/** Skills live in the brain, so the role follows the player into any body. In a round it is chosen once. */
	UPROPERTY(Replicated) uint8 Job = 0;
	UPROPERTY(Replicated) bool bJobChosen = false;
	UPROPERTY(Replicated) uint8 Squad = 0; // from 1
	/** Stands in for a quartermaster who is unconscious, without a body, inactive or missing. Ends when the real one is back. */
	UPROPERTY(Replicated) bool bActing = false;
	/** For its own player: roles with a free slot (one bit each), and whether they could stand in now. */
	UPROPERTY(Replicated) uint8 RolesOpen = 0;
	UPROPERTY(Replicated) bool bCanStandIn = false;
	/** Server only: tells a returning player from a new one. Secret: never sent to anyone. */
	FString Token;
	/** Server only: when this player last did anything. */
	double LastActive = 0;
	FRotator LastLook = FRotator::ZeroRotator;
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

/** A marked circle of ground that belongs to a side, or to nobody. */
UCLASS(Abstract)
class FLATLINE_API AZone : public AActor
{
	GENERATED_BODY()

public:
	AZone();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool Contains(const FVector& Feet) const;
	virtual double GetRadius() const { return 0; }

	UPROPERTY(ReplicatedUsing = OnRep_Side) uint8 Side = 0;
	UFUNCTION() void OnRep_Side();

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Disc;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Pole;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Paint;
};

/** The ground attackers must hold inside a base. */
UCLASS()
class FLATLINE_API ABaseZone : public AZone
{
	GENERATED_BODY()

public:
	virtual double GetRadius() const override;
	/** This side's zone, or null. */
	static ABaseZone* Find(const UWorld& World, uint8 Side);
};

/** Pays points into the pool of the side that holds it. */
UCLASS()
class FLATLINE_API AResourcePoint : public AZone
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual double GetRadius() const override;
	/** Server only. */
	void Step(double Dt, const int32 (&Present)[2]);
	void Reset();

	UPROPERTY(Replicated) FString Label;
	UPROPERTY(Replicated) uint8 Taker = 0;
	UPROPERTY(Replicated) uint8 Held = 0;
	UPROPERTY(Replicated) bool bContested = false;

private:
	FPointRules Rules;
};

namespace Flatline
{
	/** Uniform colour, dull enough not to be mistaken for blood or a splint. */
	FLATLINE_API FLinearColor SideColor(uint8 Side);
	FLATLINE_API FString SideName(uint8 Side);
}
