#pragma once

#include "CoreMinimal.h"
#include "Engine/NetConnection.h"
#include "Net/NetPacketNotify.h"
#include "Subsystems/WorldSubsystem.h"
#include "LoadTest.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogCrowd, Log, All);

/** How good one player's line is. */
struct FLine
{
	double Rtt = 0.05;    // s, there and back
	double Jitter = 0.005; // s, added at random each way
	double Loss = 0;      // share of packets, each way

	double OneWay() const { return Rtt / 2 + FMath::FRand() * Jitter; }
	bool Drops() const { return FMath::FRand() < Loss; }
	static FLine Make(FRandomStream& Random);
};

/**
 * A player without a game client. Everything the server sends is really built, and acknowledged through the engine's own packet
 * code after this line's delay, jitter and loss, so resends happen as they would. Nothing is unpacked at the far end.
 */
UCLASS(transient)
class ULoadConnection : public UNetConnection
{
	GENERATED_BODY()

public:
	virtual void LowLevelSend(void* Data, int32 CountBits, FOutPacketTraits& Traits) override;
	virtual FString LowLevelGetRemoteAddress(bool bAppendPort = false) override { return FString(); }
	virtual FString LowLevelDescribe() override { return TEXT("Load test player"); }
	virtual bool ClientHasInitializedLevel(const ULevel* TestLevel) const override { return true; }
	virtual TSharedPtr<const FInternetAddr> GetRemoteAddr() override { return nullptr; }
	virtual void InitRemoteConnection(UNetDriver*, class FSocket*, const FURL&, const class FInternetAddr&, EConnectionState, int32 = 0, int32 = 0) override {}
	virtual void InitLocalConnection(UNetDriver*, class FSocket*, const FURL&, EConnectionState, int32 = 0, int32 = 0) override {}

	void Begin(const FLine& InLine);
	/** The far end: takes in what has arrived and answers, at its own frame rate. */
	void StepFarEnd(double Now);
	/** Hands the server the answers that have arrived. */
	void Deliver(double Now);

	FLine Line;
	int64 Bytes = 0;
	int32 Packets = 0;

private:
	struct FInFlight
	{
		double At;
		TArray<uint8> Data;
		int32 Bits;
	};
	TArray<FInFlight> Down, Up;
	// What the far end knows. FNetPacketNotify itself is not exported by the engine, so the header is written by hand.
	FNetPacketNotify::SequenceHistoryT Got;
	FNetPacketNotify::SequenceNumberT InSeq, OutSeq;
	double NextAnswer = 0;
};

/**
 * -FlatlineLoad=20,40,...: fills the server up to each number of players in turn and logs what it costs. Not in shipping builds.
 * Tools/load_test.py runs it, with real clients among the players to check the simulated ones against.
 */
UCLASS()
class ULoadTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULoadTest, STATGROUP_Tickables); }

private:
	struct FInput
	{
		double At;
		float Stamp;
		FVector Accel;
		FRotator Look;
		uint8 Flags;
		bool bFire;
		double Seen;
	};
	struct FBot
	{
		TWeakObjectPtr<ULoadConnection> Connection;
		TWeakObjectPtr<APlayerController> Player;
		FLine Line;
		FVector Home = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		FVector LastSpot = FVector::ZeroVector;
		double NextMove = 0, NextGoal = 0, NextShot = 0, NextLook = 0, NextCare = 0, DownSince = 0, LastAt = 0;
		TWeakObjectPtr<class AFlatlineCharacter> Enemy;
		float Clock = 1;
		TArray<FInput> Inputs;
	};
	void AddBot();
	void Think(FBot& Bot, double Now);
	void Apply(FBot& Bot, double Now);
	void Report(double Now);
	void ResetStats(double Now);

	TArray<int32> Steps;
	int32 Step = 0;
	int32 RealPlayers = 0;
	float SoldierHz = 0; // -LoadHz=: how often soldiers are sent, to try other rates
	double StepAt = 0, MeasureFrom = 0;
	bool bMeasuring = false;
	UPROPERTY() TArray<TObjectPtr<ULoadConnection>> Connections;
	TArray<FBot> Bots;
	FRandomStream Random{ 11 };

	// Per frame, s
	double T0 = 0, T1 = 0, T2 = 0;
	double Overhead = 0, Moves = 0, Acks = 0;
	double Medicine = 0; // when measuring began
	TArray<double> Work, Receive, Moving, Game, Send;
	int64 Up = 0, Running = 0;
	int32 Shots = 0, Frames = 0, Saturated = 0, SaturatedOf = 0;
	TMap<TWeakObjectPtr<UNetConnection>, int64> RealBytes;
	FDelegateHandle Handles[3];
};
