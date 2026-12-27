#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Theatre.generated.h"

class AFlatlineCharacter;

/** Surgery needs one. Whoever lies on it stays until they act or are picked up. */
UCLASS()
class FLATLINE_API AOperatingTable : public AActor
{
	GENERATED_BODY()

public:
	AOperatingTable();
	virtual void BeginPlay() override;

	/** Where a patient's head goes; the body extends along the table's forward axis. */
	FVector GetHeadSpot() const;
	AFlatlineCharacter* GetOccupant() const;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};

/** Supply machine: a quartermaster buys medical supplies from the side's pool. On the training range everything is free. */
UCLASS()
class FLATLINE_API ASupplyCabinet : public AActor
{
	GENERATED_BODY()

public:
	ASupplyCabinet();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Whose it is; 0: free for everyone. */
	UPROPERTY(Replicated) uint8 Side = 0;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};

UENUM()
enum class EMachine : uint8 { Printer, Bodies };

/** Makes one thing at a time from the side's pool: the organ printer makes parts, the body machine makes bodies without a brain. */
UCLASS()
class FLATLINE_API AMachine : public AActor
{
	GENERATED_BODY()

public:
	AMachine();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsBusy() const { return !Making.IsNone(); }
	float GetSecondsLeft() const;
	/** Server only. */
	void Start(FName Item);
	void Reset() { Making = NAME_None; }
	/** Server only: the newcomer this body is for. */
	TWeakObjectPtr<class ABrainView> For;

	UPROPERTY(Replicated) EMachine Kind = EMachine::Printer;
	UPROPERTY(Replicated) uint8 Side = 0;
	UPROPERTY(Replicated) FName Making; // an item, or "body"
	UPROPERTY(Replicated) double DoneAt = 0;

private:
	void Finish();
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};
