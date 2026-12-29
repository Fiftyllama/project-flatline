#pragma once

#include "CoreMinimal.h"

class AFlatlineCharacter;

/** The bones of every SK_ mesh (people and gear), in the order of BONES in Art/models.py. */
namespace EBone
{
	enum Type { Root, Pelvis, Spine1, Spine2, Spine3, Neck, Head, ClavicleL, UpperArmL, LowerArmL, HandL, ThighL, CalfL, FootL, BallL, ClavicleR, UpperArmR, LowerArmR, HandR, ThighR, CalfR, FootR, BallR, Count };
	/** From a bone on the left to the same on the right. */
	inline constexpr int32 Side = ClavicleR - ClavicleL;
}

/**
 * Works out where every bone of a body is, from what it is doing. Every machine runs it: players' machines to draw the body, the server to
 * know where arms and legs can be hit. Keep to what all of them know, and take times from GetBodyTime, or picture and hits drift apart.
 */
struct FBodyMotion
{
	void Step(AFlatlineCharacter& Soldier, float DeltaTime);

	FTransform Bones[EBone::Count];
	/** The gun in the hands; GunIndex into GunPoints. */
	bool bArmed = false;
	int32 GunIndex = 0;
	FTransform Gun, Mag, Bolt;
	/** Where shots leave the gun, for the eye. */
	FVector Muzzle = FVector::ZeroVector;
	/** The drag strap: from the hand to the collar. */
	bool bStrap = false;
	FVector StrapFrom = FVector::ZeroVector, StrapTo = FVector::ZeroVector;
	double Short[2] = {}; // how far each hand falls short of its goal, cm
	double Stride = 0;    // radians, where in a step; sent by the server so that the legs agree

private:
	float Hold = 0; // 1 with the gun up, 0 with empty or hanging hands
	float Limp = 0; // 1 when unconscious: nothing holds the arms
	float Work = 0; // 1 with the hands on a patient
	float Grab = 0; // 1 with the hands on someone being moved
	FVector HandGoal = FVector::ZeroVector; // where the hands work or hold
	float LastChange = 1;
	double LastBolt = 0;
};
