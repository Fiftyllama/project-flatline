#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "SoldierAnim.generated.h"

/** The bones of every SK_ mesh (people and gear), in the order of BONES in Art/models.py. */
namespace EBone
{
	enum Type { Root, Pelvis, Spine1, Spine2, Spine3, Neck, Head, ClavicleL, UpperArmL, LowerArmL, HandL, ThighL, CalfL, FootL, BallL, ClavicleR, UpperArmR, LowerArmR, HandR, ThighR, CalfR, FootR, BallR, Count };
	/** From a bone on the left to the same on the right. */
	inline constexpr int32 Side = ClavicleR - ClavicleL;
}

USTRUCT()
struct FSoldierAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FSoldierAnimProxy() = default;
	explicit FSoldierAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FTransform> Local; // each bone from its parent
};

/** Bends the soldier's skeleton into the pose USoldierLook worked out. Runs on animation worker threads. */
UCLASS(Transient)
class USoldierAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	TArray<FTransform> Local;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FSoldierAnimProxy(this); }
};
