#pragma once

#include "CoreMinimal.h"
#include "MedicalTypes.h"

namespace Flatline::Medical
{
	/** A box on the standing body, in cm. Exactly one of Region / Organ / Bone / Artery is set. */
	struct FBodyVolume
	{
		TOptional<ERegion> Region;
		TOptional<EOrgan> Organ;
		TOptional<ERegion> Bone;    // the region it runs through
		TOptional<ERegion> Artery;
		FVector Center = FVector::ZeroVector;
		FVector Size = FVector::ZeroVector;
	};

	struct FAnatomy
	{
		double Stature = 0;
		TArray<FBodyVolume> Volumes;
	};

	/** Everything needed to place the volumes. Small enough to keep a history of for lag compensation. */
	struct FBodyPose
	{
		FVector Feet = FVector::ZeroVector;
		double Yaw = 0;
		double Stature = 0;  // cm; lower when crouched
		double Lie = 0;      // 0 upright, +1 lying on the front, -1 on the back
		double Lean = 0;     // -1 left, +1 right
		double Bow = 0;      // degrees the upper body bends forward at the hips, over a patient or a load

		/** Where the limbs really are, once worked out: [left, right][shoulder, elbow, fist] and [hip, knee, sole]. */
		bool bJointed = false;
		double Stride = 0; // radians, where in a step
		FVector Hips = FVector::ZeroVector;
		FVector Arms[2][3] = {};
		FVector Legs[2][3] = {};
	};

	struct FBodyHit
	{
		ERegion Region = ERegion::Chest;
		/** Set only when the ray passes through an organ volume. */
		TOptional<EOrgan> Organ;
		/** The ray also passes through this region's bone / artery. */
		bool bBone = false;
		bool bArtery = false;
		double Time = 1;     // 0..1 along the segment
	};

	/** How far the head and eyes move sideways at full lean. */
	inline constexpr double LeanReachCm = 32;

	/** Rotation and position of a volume in the world. OutSize is its size in that pose. */
	FLATLINEMEDICAL_API FTransform PlaceVolume(const FAnatomy& Anatomy, const FBodyVolume& Volume, const FBodyPose& Pose, FVector& OutSize);

	/** The same for arms and legs of a jointed pose: up to two boxes, along the upper and lower part. Returns how many; 0 for anything else. */
	FLATLINEMEDICAL_API int32 PlaceLimb(const FAnatomy& Anatomy, const FBodyVolume& Volume, const FBodyPose& Pose, FTransform (&Out)[2], FVector (&OutSize)[2]);

	/** First region the segment enters and the first organ it passes through, if any. Missing: one bit per lost region. */
	FLATLINEMEDICAL_API TOptional<FBodyHit> TraceBody(const FAnatomy& Anatomy, const FBodyPose& Pose, const FVector& Start, const FVector& End, uint32 Missing = 0);

	FLATLINEMEDICAL_API FBodyPose BlendPose(const FBodyPose& A, const FBodyPose& B, double Alpha);
}
