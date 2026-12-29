#include "SoldierAnim.h"

void FSoldierAnimProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	Local = CastChecked<USoldierAnim>(Instance)->Local;
}

bool FSoldierAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const int32 Index = Output.Pose.GetBoneContainer().MakeMeshPoseIndex(Bone).GetInt();
		if (Local.IsValidIndex(Index))
		{
			Output.Pose[Bone] = Local[Index];
		}
	}
	return true;
}
