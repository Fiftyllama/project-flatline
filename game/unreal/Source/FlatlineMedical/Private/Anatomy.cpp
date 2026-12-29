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
		return FTransform(Heading * Tilt, Pose.Feet + Heading.RotateVector(Local));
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
			FVector Size;
			const FTransform Place = PlaceVolume(Anatomy, Volume, Pose, Size);
			FVector Location, Normal;
			float Time = 0;
			if (!FMath::LineExtentBoxIntersection(FBox(-Size * 0.5, Size * 0.5), Place.InverseTransformPosition(Start),
				Place.InverseTransformPosition(End), FVector::ZeroVector, Location, Normal, Time))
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
		return Out;
	}
}
