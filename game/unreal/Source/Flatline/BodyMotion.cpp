#include "BodyMotion.h"

#include "Art.h"
#include "ArtPoints.h"
#include "CareComponent.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "WeaponComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	// Lengths of the skeleton in Art/models.py, cm.
	constexpr double UpperArmCm = 30, ForearmCm = 29, WristCm = 22; // to the middle of the fist, and to the wrist
	constexpr double ThighCm = 38, ShinCm = 36, AnkleCm = 7;
	constexpr double SpineCm = 71; // hips to skull
	constexpr double SpineAt[] = { 0, 12 / SpineCm, 28 / SpineCm, 44 / SpineCm, 64 / SpineCm, 1 };
	constexpr double CrouchedShare = 0.32; // how much shorter the boxes are when crouched

	/** Angle a spine of length 1 must bend through for its ends to be Chord apart. */
	double SpineBend(double Chord)
	{
		double Low = 0, High = UE_DOUBLE_PI * 1.4;
		for (int32 i = 0; i < 18; ++i)
		{
			const double Half = (Low + High) / 4;
			(FMath::Sin(Half) / Half > Chord ? Low : High) = Half * 2;
		}
		return Low;
	}

	/** 0 before A, 1 after B, smooth in between. */
	float Between(double At, float A, float B) { return FMath::SmoothStep(A, B, static_cast<float>(At)); }
}

void FBodyMotion::Step(AFlatlineCharacter& Soldier, float DeltaTime)
{
	const FAnatomy& Anatomy = Content::GetMedicalTables()->Anatomy;
	const FVisibleBody& Look = Soldier.GetMedical()->GetVisible();
	const FBodyPose& Stand = Soldier.GetPose();
	const UWeaponComponent& Weapon = *Soldier.GetWeapon();
	FBodyPose Plain = Stand; // without last frame's limbs
	Plain.bJointed = false;
	FBodyPose Limbs = Plain;

	// The hit boxes give the frame of the body.
	FTransform Boxes[NumRegions];
	double Squash = 1;
	FQuat Turn = FQuat::Identity;
	for (const FBodyVolume& Volume : Anatomy.Volumes)
	{
		if (Volume.Region)
		{
			FVector Size;
			Boxes[static_cast<int32>(*Volume.Region)] = PlaceVolume(Anatomy, Volume, Plain, Size);
			Squash = Size.Z / Volume.Size.Z;
		}
	}
	Turn = Boxes[static_cast<int32>(ERegion::Groin)].GetRotation(); // the hips never bow
	auto Box = [&](ERegion Region) -> const FTransform& { return Boxes[static_cast<int32>(Region)]; };
	auto From = [&](ERegion Region, const FVector& Offset) { return Box(Region).TransformPositionNoScale(Offset * FVector(1, 1, Squash)); };
	const FVector Front = Turn.GetForwardVector(), Right = Turn.GetRightVector(), Up = Turn.GetUpVector();
	const double Lying = FMath::Abs(Stand.Lie), Upright = 1 - Lying;
	const double Crouch = FMath::Clamp((1 - Squash) / CrouchedShare, 0.0, 1.0) * Upright;

	// ---- What the hands are doing ----
	const int32 Index = Weapon.GetIndex();
	bArmed = Look.bConscious && Weapon.HandsFree() && Index != INDEX_NONE && Index < UE_ARRAY_COUNT(GunPoints);
	const AFlatlineCharacter* Patient = Look.bConscious ? Soldier.GetCare()->GetJob().Patient.Get() : nullptr;
	const AFlatlineCharacter* Load = Look.bConscious ? Soldier.GetHaul()->GetLoad() : nullptr;
	Hold = FMath::FInterpConstantTo(Hold, bArmed ? 1.f : 0.f, DeltaTime, 7.f);
	Limp = FMath::FInterpConstantTo(Limp, Look.bConscious ? 0.f : 1.f, DeltaTime, 4.f);
	Work = FMath::FInterpConstantTo(Work, Patient ? 1.f : 0.f, DeltaTime, 4.f);
	Grab = FMath::FInterpConstantTo(Grab, Load && !Patient ? 1.f : 0.f, DeltaTime, 4.f);
	if (const AFlatlineCharacter* Other = Patient ? Patient : Load)
	{
		// Where the treatment happens: the chest, the limb it names, or else the worst wound to be seen. Someone dragged is held by the collar.
		using EAction = Content::ECareAction;
		const FCareJob& Job = Soldier.GetCare()->GetJob();
		const EAction Action = static_cast<EAction>(Job.Action);
		const bool bLimb = Action == EAction::Tourniquet || Action == EAction::Release || Action == EAction::Splint || Action == EAction::SetFracture || Action == EAction::RemoveLimb || Action == EAction::AttachLimb;
		const bool bWound = Action == EAction::Pack || Action == EAction::Dress || Action == EAction::Suture;
		ERegion Place = Patient && bLimb && Job.Arg < NumRegions ? static_cast<ERegion>(Job.Arg) : ERegion::Chest;
		const FVisibleBody& Theirs = Other->GetMedical()->GetVisible();
		for (int32 i = 0; Patient && bWound && i < NumRegions; ++i)
		{
			if ((Theirs.Arterial ? Theirs.Arterial : Theirs.Bleeding) & (1 << i))
			{
				Place = static_cast<ERegion>(i);
				break;
			}
		}
		for (const FBodyVolume& Volume : Anatomy.Volumes)
		{
			if (Volume.Region && *Volume.Region == Place)
			{
				FVector Size;
				FTransform At = PlaceVolume(Anatomy, Volume, Other->GetPose(), Size);
				FTransform Parts[2];
				FVector Sizes[2];
				if (const int32 Found = PlaceLimb(Anatomy, Volume, Other->GetPose(), Parts, Sizes))
				{
					// The half of the limb that is nearer.
					const FVector Reach = Stand.Feet + FRotator(0, Stand.Yaw, 0).RotateVector(FVector(35, 0, 0));
					const int32 Which = Found > 1 && FVector::DistSquared(Parts[1].GetLocation(), Reach) < FVector::DistSquared(Parts[0].GetLocation(), Reach) ? 1 : 0;
					At = Parts[Which];
					Size = Sizes[Which];
				}
				// Along a limb, the nearest part of it.
				const double Near = FMath::Clamp(At.InverseTransformPositionNoScale(Stand.Feet + FRotator(0, Stand.Yaw, 0).RotateVector(FVector(35, 0, 0))).Z, -Size.Z * 0.42, Size.Z * 0.42);
				const FVector Goal = At.TransformPositionNoScale(FVector(0, 0, !Patient ? Size.Z * 0.42 : Place == ERegion::Chest ? 0 : Near)) + FVector(0, 0, Patient ? 13 : 4);
				HandGoal = Work + Grab < 0.3f ? Goal : FMath::VInterpTo(HandGoal, Goal, DeltaTime, 12.f);
			}
		}
	}

	// ---- Hips, spine and head ----
	const FVector Speed = Soldier.GetVelocity() * FVector(1, 1, 0);
	Stride = FMath::Fmod(Stride + Speed.Size() * DeltaTime * UE_DOUBLE_PI / 78, UE_DOUBLE_TWO_PI);
	if (Soldier.GetLocalRole() == ROLE_SimulatedProxy)
	{
		// Quickly into step with the server, carried on from its last word like the position is.
		const double Theirs = Soldier.GetServerStride() + Speed.Size() * (Soldier.GetShownServerTime() - Soldier.GetReplicatedServerLastTransformUpdateTimeStamp()) * UE_DOUBLE_PI / 78;
		Stride += FMath::UnwindRadians(Theirs - Stride) * FMath::Min(1.f, DeltaTime * 12);
	}
	const double Pace = FMath::Clamp(Speed.Size() / 260, 0.0, 1.0) * Upright;
	const FVector Skull = Box(ERegion::Head).TransformPositionNoScale(FVector(0, 0, -9));
	const double Buckle = Limp * FMath::Sin(Lying * UE_DOUBLE_PI); // knees give way first, while falling
	FVector Hips = From(ERegion::Groin, FVector(0, 0, 4)) - Front * (16 * Crouch) - Up * (18 * Crouch) - FVector(0, 0, 26 * Buckle)
		- FVector(0, 0, 2.5 * Pace * FMath::Abs(FMath::Sin(Stride)));
	Hips.Z = FMath::Max(Hips.Z, Stand.Feet.Z + 11);
	const bool bSlung = Soldier.GetHaul()->GetHauledMode() == EHaul::Carry; // over someone's shoulders: the back drapes and everything loose hangs
	if (bSlung)
	{
		Hips += Up * 5 - FVector(0, 0, 20);
	}
	const FVector Chord = Skull - Hips;
	const double Length = Chord.Size();
	const FVector Along = Chord.GetSafeNormal(UE_SMALL_NUMBER, Up);
	const FVector Hunch = bSlung ? FVector::UpVector : -Front;
	const FVector Bulge = (Hunch - Along * FVector::DotProduct(Hunch, Along)).GetSafeNormal();
	const double Bend = Length < SpineCm * 0.998 ? SpineBend(Length / SpineCm) : 0;
	const FRotator Aim(Soldier.GetLookRotation().Pitch, Stand.Yaw, 0);
	const double Blade = 14 * Hold + 5 * Pace * FMath::Sin(Stride) * (1 - Hold); // left shoulder towards the target, or swinging with the step

	Bones[EBone::Root] = FTransform(FRotator(0, Stand.Yaw, 0), Stand.Feet);
	for (int32 i = 0; i < UE_ARRAY_COUNT(SpineAt); ++i)
	{
		const double At = SpineAt[i], Angle = Bend * (0.5 - At);
		const FVector Place = Bend > 0.01 ? Hips + (Along * (FMath::Sin(Bend / 2) - FMath::Sin(Angle)) + Bulge * (FMath::Cos(Angle) - FMath::Cos(Bend / 2))) * (SpineCm / Bend) : Hips + Chord * At;
		const FVector Way = Along * FMath::Cos(Angle) + Bulge * FMath::Sin(Angle);
		Bones[EBone::Pelvis + i] = FTransform(FRotationMatrix::MakeFromZX(Way, Front).ToQuat() * FRotator(0, Blade * FMath::Min(1.0, At / SpineAt[3]), 0).Quaternion(), Place);
	}
	const FRotator Gaze(FMath::Clamp(Soldier.GetLookRotation().Pitch, -40.0, 40.0) * Upright - 0.55 * Stand.Bow, 0, 0);
	Bones[EBone::Head].SetRotation(Turn * FQuat::Slerp(Gaze.Quaternion(), FRotator(-8, 14, 12).Quaternion(), Limp));

	// ---- The gun, against the shoulder and along the line of sight ----
	const FGunPoints& Points = GunPoints[bArmed ? Index : 0];
	const bool bLong = bArmed && Weapon.GetSpec().bTwoHanded;
	const double Folded = 13 * FMath::Max(Crouch, Lying); // closer when the shoulders are not square under the head
	GunIndex = bArmed ? Index : 0;

	// Changing the magazine or working the bolt, with the same moments as in the player's own view (UWeaponComponent::ShowView).
	const FHandling& Handling = Weapon.GetHandling();
	const double Clock = Soldier.GetBodyTime();
	const double Since = Clock - Handling.StartedAt;
	const bool bManual = bArmed && Weapon.GetSpec().bManualAction;
	const float Change = bArmed && Handling.Kind == EHandling::Reload && Since >= 0 && Since < Handling.Seconds ? static_cast<float>(Since / Handling.Seconds) : 1;
	const bool bWorking = bManual && Handling.Kind == EHandling::Bolt && Since >= 0 && Since < 0.7;
	const float Busy = Change < 1 ? Between(Change, 0, 0.12f) * (1 - Between(Change, 0.86f, 1)) : 0;
	const float MagGone = Change < 1 ? Between(Change, 0.12f, 0.34f) * (1 - Between(Change, 0.46f, 0.67f)) : 0;
	const float ToMag = Change < 1 ? Between(Change, 0.02f, 0.12f) * (1 - Between(Change, 0.68f, 0.8f)) : 0;
	const float ToBolt = Change < 1 ? (bManual ? Between(Change, 0.7f, 0.77f) * (1 - Between(Change, 0.95f, 1)) : 0) : bWorking ? FMath::Min(1.f, static_cast<float>(Since) / 0.06f) * (1 - Between(Since, 0.5f, 0.62f)) : 0;
	const float BoltBack = Change < 1 ? Between(Change, 0.8f, 0.86f) * (1 - Between(Change, 0.9f, 0.94f)) : bWorking ? Between(Since, 0.1f, 0.22f) * (1 - Between(Since, 0.27f, 0.42f)) : 0;
	const FVector Grip = Soldier.GetEyeLocation() + Aim.RotateVector((bLong ? FVector(27 - Folded, 13, -17) : FVector(42 - Folded, 8, -12)) + FVector(-4, -2, -5) * Busy);
	const FQuat GunTurn = Aim.Quaternion() * FRotator(15 * Busy, -9 * Busy, -26 * Busy).Quaternion();
	const FVector Pouch = Hips + Along * 16 + Front * 15 - Right * 9; // where the next magazine comes from
	const FVector MagPlace = FMath::Lerp(Grip + GunTurn.RotateVector(Points.Mag), Pouch, MagGone);
	Gun = FTransform(GunTurn, Grip);
	Mag = FTransform(GunTurn, MagPlace);
	Bolt = FTransform(GunTurn, Grip + GunTurn.RotateVector(FVector(-Points.BoltRun * BoltBack, 0, 0)));
	Muzzle = bArmed ? Grip + GunTurn.RotateVector(Points.Muzzle) : Soldier.GetEyeLocation();
	if (Soldier.GetNetMode() != NM_DedicatedServer && !Soldier.IsLocallyControlled())
	{
		auto Sound = [&](float Moment, Sounds::ECue Cue) { if (Change >= Moment && LastChange < Moment) Sounds::PlayAt(Soldier.GetWorld(), Cue, Grip); };
		Sound(0.14f, Sounds::ECue::MagOut);
		Sound(0.66f, Sounds::ECue::MagIn);
		Sound(0.84f, Sounds::ECue::BoltBack);
		if (bWorking && LastBolt != Handling.StartedAt)
		{
			LastBolt = Handling.StartedAt;
			Sounds::PlayAt(Soldier.GetWorld(), Sounds::ECue::BoltBack, Grip);
		}
	}
	LastChange = Change;

	// ---- Arms and legs ----
	const FTransform& Ribs = Bones[EBone::Spine3];
	bStrap = Grab > 0.5f && Load && Soldier.GetHaul()->GetMode() == EHaul::Drag;
	for (int32 s = 0; s < 2; ++s)
	{
		const double Way = s ? 1 : -1;
		const int32 Across = s ? EBone::Side : 0;
		const double Phase = Stride + (s ? UE_DOUBLE_PI : 0);

		const FVector Shoulder = Ribs.TransformPositionNoScale(FVector(-1, 25 * Way, 15));
		FVector Hand = Shoulder + Ribs.TransformVectorNoScale(FVector(8, 5 * Way, -55)) - Speed.GetSafeNormal() * FMath::Sin(Phase) * 20 * Pace; // hanging, swinging against the legs
		if (Limp > 0)
		{
			// Thrown out to the sides on the ground, not both alike.
			FVector Flung = Shoulder + Right * Way * (s ? 38 : 46) + Up * (s ? 26 : -24);
			Flung.Z = FMath::Lerp(Hand.Z, Stand.Feet.Z + 5, Lying);
			Hand = FMath::Lerp(Hand, bSlung ? Shoulder + Up * (s ? 6 : 13) - FVector(0, 0, 56) : Flung, Limp * Lying);
		}
		if (Hold > 0)
		{
			const FVector OnGun = s ? Grip + GunTurn.RotateVector(FMath::Lerp(Points.Right, FVector(-3 - Points.BoltRun * BoltBack, 5.5, 3), ToBolt))
				: FMath::Lerp(Grip + GunTurn.RotateVector(Points.Left), MagPlace + GunTurn.RotateVector(FVector(0, -1.5, -6)), ToMag);
			Hand = FMath::Lerp(Hand, OnGun, FMath::SmoothStep(0.f, 1.f, Hold));
		}
		if (Work > 0)
		{
			// Both hands busy around the wound, never still.
			// On the chest for CPR: both hands together, pressing down, about 110 a minute.
			const bool bPress = Patient && static_cast<Content::ECareAction>(Soldier.GetCare()->GetJob().Action) == Content::ECareAction::Cpr;
			const FVector Fuss = bPress ? FVector(0, 0, -5 * FMath::Max(0.0, FMath::Sin(Clock * 11.5))) : FVector(3 * FMath::Sin(Clock * 5.1 + s * 2.2), 2.5 * FMath::Sin(Clock * 6.7 + s), 1.8 * FMath::Sin(Clock * 8.3 + s * 1.4));
			Hand = FMath::Lerp(Hand, HandGoal + Right * Way * (bPress ? 2 : 6) + Fuss, FMath::SmoothStep(0.f, 1.f, Work));
		}
		else if (Grab > 0 && Load && Soldier.GetHaul()->GetMode() == EHaul::Drag)
		{
			if (s == 0)
			{
				Hand = FMath::Lerp(Hand, Shoulder + (HandGoal - Shoulder).GetSafeNormal() * 56, FMath::SmoothStep(0.f, 1.f, Grab)); // pulling the strap; a pistol stays in the right
			}
		}
		else if (Grab > 0)
		{
			// Holding on to the arm and leg that hang down in front, of someone across the shoulders.
			Hand = FMath::Lerp(Hand, Shoulder + Front * 24 + Right * Way * 10 - Up * 6, FMath::SmoothStep(0.f, 1.f, Grab));
		}
		const FVector Pole = FMath::Lerp(Right * Way * 0.7 - Up - Front * 0.25, Right * Way + FVector(0, 0, 0.3), Limp * Lying);
		const FVector Wanted = Hand;
		const FVector Elbow = Art::Bend(Shoulder, Hand, UpperArmCm, ForearmCm, Pole);
		Short[s] = FVector::Dist(Wanted, Hand);
		const FQuat Lower = Art::Along(Elbow, Hand, Hold > 0.5f ? Aim.Vector() + FVector(0, 0, 1) : Front);
		Bones[EBone::ClavicleL + Across] = FTransform(Ribs.GetRotation(), Ribs.TransformPositionNoScale(FVector(-1, 7 * Way, 15)));
		Bones[EBone::UpperArmL + Across] = FTransform(Art::Along(Shoulder, Elbow, Front), Shoulder);
		Bones[EBone::LowerArmL + Across] = FTransform(Lower, Elbow);
		Bones[EBone::HandL + Across] = FTransform(Lower, Elbow + (Hand - Elbow).GetSafeNormal() * WristCm);

		FVector (&Arm)[3] = Limbs.Arms[s];
		Arm[0] = Shoulder;
		Arm[1] = Elbow;
		Arm[2] = Hand;

		// Feet travel with the ground while walking; crouched, one is ahead of the other.
		const FVector Hip = Bones[EBone::Pelvis].TransformPositionNoScale(FVector(0, 9.5 * Way, -11));
		const ERegion Leg = s ? ERegion::LegR : ERegion::LegL;
		FVector Foot = From(Leg, FVector((s ? -11 : 9) * Hold * (1 - Pace), -Way, -44 + AnkleCm / FMath::Max(Squash, 0.3))) + Front * ((s ? -20 : 13) * Crouch * (1 - Pace))
			+ Speed.GetSafeNormal() * FMath::Sin(Phase) * 36 * Pace + FVector(0, 0, FMath::Max(0.0, FMath::Cos(Phase)) * 15 * Pace);
		Foot += (Right * Way * (s ? 14 : 5) + Up * (s ? 16 : 0)) * (Limp * Lying);
		if (bSlung)
		{
			Foot = Hip - Up * (s ? 20 : 12) - FVector(0, 0, s ? 66 : 70);
		}
		const FVector Toes = (Front + Right * Way * (0.25 + 0.5 * Limp * Lying)).GetSafeNormal();
		const FVector Knee = Art::Bend(Hip, Foot, ThighCm, ShinCm, Toes);
		const double Heel = 32 * Pace * FMath::Max(0.0, -FMath::Sin(Phase)) + (s ? 38 * Crouch * (1 - Pace) : 0); // lifted behind
		const FQuat Sole = FRotationMatrix::MakeFromZX(Up, Toes).ToQuat() * FRotator(-Heel, 0, 0).Quaternion();
		Bones[EBone::ThighL + Across] = FTransform(Art::Along(Hip, Knee, Toes), Hip);
		Bones[EBone::CalfL + Across] = FTransform(Art::Along(Knee, Foot, Toes), Knee);
		Bones[EBone::FootL + Across] = FTransform(Sole, Foot);
		Bones[EBone::BallL + Across] = FTransform(Sole * FRotator(Heel * 0.8, 0, 0).Quaternion(), Foot + Sole.RotateVector(FVector(10, 0, -4)));

		FVector (&LegAt)[3] = Limbs.Legs[s];
		LegAt[0] = Hip;
		LegAt[1] = Knee;
		LegAt[2] = Foot - Sole.GetUpVector() * AnkleCm;
		if (s == 0)
		{
			StrapFrom = Hand;
			StrapTo = HandGoal;
		}
	}

	Limbs.bJointed = true;
	Limbs.Stride = Stride;
	Limbs.Hips = Bones[EBone::Pelvis].GetLocation();
	Soldier.SetLimbs(Limbs);
}
