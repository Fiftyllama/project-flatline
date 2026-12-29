#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SoldierLook.generated.h"

class AFlatlineCharacter;
class UStaticMeshComponent;

/**
 * What a soldier looks like: jointed pieces in the old console style. Head and torso sit exactly on their hit boxes; arms reach for
 * the gun and legs step, which the boxes for arms and legs (anatomy.json) do not do yet. Made on players' machines only.
 */
UCLASS()
class USoldierLook : public UActorComponent
{
	GENERATED_BODY()

public:
	void Build(AFlatlineCharacter& Soldier);
	void Clear();
	/** Once a frame, after the pose. */
	void Pose(AFlatlineCharacter& Soldier, float DeltaTime);
	/** Where shots of this soldier leave the gun, as shown here. */
	FVector GetMuzzle() const { return Muzzle; }

private:
	enum EPiece { Head, Chest, Groin, UpperArmL, UpperArmR, ForearmL, ForearmR, ThighL, ThighR, ShinL, ShinR, FootL, FootR, Gun, GunMag, GunBolt, Count };

	void Put(EPiece Piece, const FVector& At, const FQuat& Turn, const FVector& Size = FVector::OneVector);
	void Model(EPiece Piece, const TCHAR* Name);

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	TArray<FName> Models;
	TArray<uint32> Painted;
	uint8 Side = 255;
	int32 GunIndex = -2;
	double Stride = 0;
	float Hold = 0; // 1 with the gun up, 0 with empty or hanging hands
	FVector Muzzle = FVector::ZeroVector;
};
