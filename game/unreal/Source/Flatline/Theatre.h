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

/** Training range only: free medical supplies until the supply machine exists (U3). */
UCLASS()
class FLATLINE_API ASupplyCabinet : public AActor
{
	GENERATED_BODY()

public:
	ASupplyCabinet();
	virtual void BeginPlay() override;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};
