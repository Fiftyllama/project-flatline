#pragma once

#include "CoreMinimal.h"
#include "Anatomy.h"
#include "Components/ActorComponent.h"
#include "SoldierLook.generated.h"

class AFlatlineCharacter;
class UStaticMeshComponent;

/**
 * What a soldier looks like: one skinned body in the old console style, bent every frame to fit what they are doing. The head sits exactly on
 * its hit box; arms and legs reach and step, which the boxes for them (anatomy.json) do not do yet. Made on players' machines only.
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
	double Stride = 0;
	float Hold = 0; // 1 with the gun up, 0 with empty or hanging hands
	float Limp = 0; // 1 when unconscious: nothing holds the arms
	float Work = 0; // 1 with the hands on a patient
	float Grab = 0; // 1 with the hands on someone being moved
	FVector HandGoal = FVector::ZeroVector; // where the hands work or hold
	FVector Muzzle = FVector::ZeroVector;
	double Short[2] = {};
	FVector Sent[2]; // where the hands were last put
};
