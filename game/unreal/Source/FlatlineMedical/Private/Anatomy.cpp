#include "Anatomy.h"

namespace Flatline::Medical
{
	namespace
	{
		constexpr double EyeLine = 162;       // the lying body is placed so the eyes stay over the feet position
		constexpr double LyingHeight = 20;    // body centreline above the ground when lying
		constexpr double LeanFrom = 80;       // hips do not move; the lean grows to full at the eye line
	}

	FTransform PlaceVolume(const FAnatomy& Anatomy, const FBodyVolume& Volume, const FBodyPose& Pose, FVector& OutSize)
	{
		const double Scale = Pose.Stature / Anatomy.Stature;
		OutSize = Volume.Size * FVector(1, 1, Scale);

		const double Upright = 1.0 - FMath::Abs(Pose.Lie);
		const double LeanShare = FMath::Clamp((Volume.Center.Z - LeanFrom) / (EyeLine - LeanFrom), 0.0, 1.0);
		double X = Volume.Center.X;
		const double Y = Volume.Center.Y + Pose.Lean * LeanReachCm * LeanShare * Upright;
		double Z = Volume.Center.Z * Scale;

		// Everything above the hips but the hips themselves turns about them.
		constexpr double HipLine = 92;
		const double Bow = Volume.Center.Z > HipLine ? FMath::DegreesToRadians(Pose.Bow) * Upright : 0;
		if (Bow != 0)
		{
			const double Above = Z - HipLine * Scale, Ahead = X;
			X = Ahead * FMath::Cos(Bow) + Above * FMath::Sin(Bow);
			Z = HipLine * Scale + Above * FMath::Cos(Bow) - Ahead * FMath::Sin(Bow);
		}

		double Sin, Cos;
		FMath::SinCos(&Sin, &Cos, Pose.Lie * UE_DOUBLE_HALF_PI);
		const FVector Local(Cos * X + Sin * (Z - EyeLine), Y, Cos * Z - Sin * X + FMath::Abs(Sin) * LyingHeight);

		const FQuat Heading = FRotator(0, Pose.Yaw, 0).Quaternion();
		const FQuat Tilt = FRotator(-90.0 * Pose.Lie - FMath::RadiansToDegrees(Bow), 0, 0).Quaternion();
		if (Pose.bJointed && Volume.Region == ERegion::Groin)
		{
			return FTransform(Heading * Tilt, Pose.Hips - (Heading * Tilt).GetUpVector() * 4); // sinks and shifts in a crouch
		}
		return FTransform(Heading * Tilt, Pose.Feet + Heading.RotateVector(Local));
	}

	int32 PlaceLimb(const FAnatomy& Anatomy, const FBodyVolume& Volume, const FBodyPose& Pose, FTransform (&Out)[2], FVector (&OutSize)[2])
	{
		const TOptional<ERegion>& Part = Volume.Region ? Volume.Region : Volume.Bone ? Volume.Bone : Volume.Artery;
		if (!Pose.bJointed || !Part || (*Part != ERegion::ArmL && *Part != ERegion::ArmR && *Part != ERegion::LegL && *Part != ERegion::LegR))
		{
			return 0;
		}
		const bool bArm = *Part == ERegion::ArmL || *Part == ERegion::ArmR;
		const int32 Side = *Part == ERegion::ArmR || *Part == ERegion::LegR ? 1 : 0;
		const FVector (&Joints)[3] = bArm ? Pose.Arms[Side] : Pose.Legs[Side];
		// Heights of the joints on the standing body the volumes were measured on.
		static constexpr double ArmRest[] = { 151, 121, 92 }, LegRest[] = { 81, 43, 0 };
		const double (&Rest)[3] = bArm ? ArmRest : LegRest;
		FVector Offset = FVector::ZeroVector;
		for (const FBodyVolume& Whole : Anatomy.Volumes)
		{
			if (Whole.Region && *Whole.Region == *Part)
			{
				Offset = (Volume.Center - Whole.Center) * FVector(1, 1, 0);
			}
		}
		const FVector Right = (FRotator(0, Pose.Yaw, 0).Quaternion() * FRotator(-90.0 * Pose.Lie, 0, 0).Quaternion()).GetRightVector();
		const double Top = FMath::Min(Volume.Center.Z + Volume.Size.Z / 2, Rest[0] + 4), Bottom = Volume.Center.Z - Volume.Size.Z / 2;
		int32 Count = 0;
		for (int32 i = 0; i < 2; ++i)
		{
			const double High = i == 0 ? Top : FMath::Min(Top, Rest[1]), Low = i == 0 ? FMath::Max(Bottom, Rest[1]) : FMath::Max(Bottom, Rest[2] - 2);
			const FVector Way = Joints[i] - Joints[i + 1];
			if (High - Low < 1 || Way.IsNearlyZero())
			{
				continue;
			}
			const double Stretch = Way.Size() / (Rest[i] - Rest[i + 1]);
			const FQuat Turn = FRotationMatrix::MakeFromZY(Way, Right).ToQuat();
			OutSize[Count] = FVector(Volume.Size.X, Volume.Size.Y, (High - Low) * Stretch);
			Out[Count++] = FTransform(Turn, Joints[i + 1] + Way.GetSafeNormal() * (((High + Low) / 2 - Rest[i + 1]) * Stretch) + Turn.RotateVector(Offset));
		}
		return Count;
	}

	TOptional<FBodyHit> TraceBody(const FAnatomy& Anatomy, const FBodyPose& Pose, const FVector& Start, const FVector& End, uint32 Missing)
	{
		TOptional<ERegion> Region;
		TOptional<EOrgan> Organ;
		double RegionTime = 2;
		double OrganTime = 2;
		uint32 Bones = 0;
		uint32 Arteries = 0;
		for (const FBodyVolume& Volume : Anatomy.Volumes)
		{
			const TOptional<ERegion>& Part = Volume.Region ? Volume.Region : Volume.Bone ? Volume.Bone : Volume.Artery;
			if (Part && Missing & (1u << static_cast<int32>(*Part)))
			{
				continue;
			}
			FTransform Places[2];
			FVector Sizes[2];
			int32 Count = PlaceLimb(Anatomy, Volume, Pose, Places, Sizes);
			if (Count == 0)
			{
				Places[Count] = PlaceVolume(Anatomy, Volume, Pose, Sizes[Count]);
				++Count;
			}
			float Time = 2;
			for (int32 i = 0; i < Count; ++i)
			{
				FVector Location, Normal;
				float At = 0;
				if (FMath::LineExtentBoxIntersection(FBox(-Sizes[i] * 0.5, Sizes[i] * 0.5), Places[i].InverseTransformPosition(Start),
					Places[i].InverseTransformPosition(End), FVector::ZeroVector, Location, Normal, At))
				{
					Time = FMath::Min(Time, At);
				}
			}
			if (Time > 1)
			{
				continue;
			}
			if (Volume.Region && Time < RegionTime)
			{
				Region = Volume.Region;
				RegionTime = Time;
			}
			else if (Volume.Organ && Time < OrganTime)
			{
				Organ = Volume.Organ;
				OrganTime = Time;
			}
			else if (Volume.Bone)
			{
				Bones |= 1u << static_cast<int32>(*Volume.Bone);
			}
			else if (Volume.Artery)
			{
				Arteries |= 1u << static_cast<int32>(*Volume.Artery);
			}
		}
		if (!Region)
		{
			return {};
		}
		const uint32 Bit = 1u << static_cast<int32>(*Region);
		return FBodyHit{ *Region, Organ, (Bones & Bit) != 0, (Arteries & Bit) != 0, RegionTime };
	}

	FBodyPose BlendPose(const FBodyPose& A, const FBodyPose& B, double Alpha)
	{
		FBodyPose Out;
		Out.Feet = FMath::Lerp(A.Feet, B.Feet, Alpha);
		Out.Yaw = A.Yaw + FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw) * Alpha;
		Out.Stature = FMath::Lerp(A.Stature, B.Stature, Alpha);
		Out.Lie = FMath::Lerp(A.Lie, B.Lie, Alpha);
		Out.Lean = FMath::Lerp(A.Lean, B.Lean, Alpha);
		Out.Bow = FMath::Lerp(A.Bow, B.Bow, Alpha);
		Out.bJointed = A.bJointed && B.bJointed;
		Out.Hips = FMath::Lerp(A.Hips, B.Hips, Alpha);
		Out.Stride = A.Stride + FMath::UnwindRadians(B.Stride - A.Stride) * Alpha;
		for (int32 s = 0; s < 2; ++s)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				Out.Arms[s][i] = FMath::Lerp(A.Arms[s][i], B.Arms[s][i], Alpha);
				Out.Legs[s][i] = FMath::Lerp(A.Legs[s][i], B.Legs[s][i], Alpha);
			}
		}
		return Out;
	}
}
