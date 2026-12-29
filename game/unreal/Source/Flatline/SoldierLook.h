#pragma once

#include "CoreMinimal.h"
#include "Anatomy.h"
#include "Components/ActorComponent.h"
#include "SoldierLook.generated.h"

class AFlatlineCharacter;
class UStaticMeshComponent;

/**
 * What a soldier looks like: one skinned body in the old console style, shown in the pose from FBodyMotion, which is
 * also what bullets are tested against. Made on players' machines only.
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
	/** For tests: how far each hand falls short of its goal, and how far the bones really shown are from the pose worked out, cm. */
	FString GetReach() const;

private:
	enum EPiece { Gun, GunMag, GunBolt, StumpArmL, StumpArmR, StumpLegL, StumpLegR, Strap, Count };

	void Put(EPiece Piece, const FVector& At, const FQuat& Turn, const FVector& Size = FVector::OneVector);
	void Model(EPiece Piece, const TCHAR* Name);
	/** Colours for wounds, bandages and lost limbs. */
	void Paint(AFlatlineCharacter& Soldier, bool bShown, bool bArmed);

	UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> Skins; // one per region
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	UPROPERTY() TArray<TObjectPtr<class USkeletalMeshComponent>> Gear; // bends with Body
	TArray<FName> Models;
	uint32 Painted[Flatline::Medical::NumRegions] = {};
	uint8 HiddenLimbs = 0;
	uint8 Side = 255;
	uint8 Person = 255;
	int32 GunIndex = -2;
	double Short[2] = {};
	FVector Sent[2]; // where the hands were last put
};
