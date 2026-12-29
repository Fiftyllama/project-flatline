#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BodyMotion.h"
#include "SoldierAnim.generated.h"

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
