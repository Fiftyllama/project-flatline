#include "SoldierLook.h"

#include "Art.h"
#include "ArtPoints.h"
#include "CareComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "SoldierAnim.h"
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
}

void USoldierLook::Build(AFlatlineCharacter& Soldier)
{
	Clear();
	Body = NewObject<USkeletalMeshComponent>(&Soldier);
	Body->SetupAttachment(Soldier.GetCapsuleComponent());
	Body->SetUsingAbsoluteLocation(true);
	Body->SetUsingAbsoluteRotation(true);
	Body->SetUsingAbsoluteScale(true);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Body->SetBoundsScale(1.5f); // lying down it reaches outside the bounds of the standing body
	Body->SetOwnerNoSee(true);
	Body->RegisterComponent();
	Body->AddTickPrerequisiteActor(&Soldier); // the pose is worked out in its tick
	for (const TCHAR* Name : { TEXT("vest"), TEXT("helmet"), TEXT("pack") })
	{
		USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(&Soldier);
		Part->SetupAttachment(Body);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Art/Models/SK_%s.SK_%s"), Name, Name)));
		Part->SetBoundsScale(1.5f);
		Part->SetVisibility(false);
		Part->RegisterComponent();
		Part->SetLeaderPoseComponent(Body);
		Gear.Add(Part);
	}
	const TCHAR* Names[] = { TEXT("rifle"), TEXT("rifle_mag"), TEXT("rifle_bolt"), TEXT("stump"), TEXT("stump"), TEXT("stump"), TEXT("stump"), TEXT("strap") };
	static_assert(UE_ARRAY_COUNT(Names) == Count);
	for (const TCHAR* Name : Names)
	{
		UStaticMeshComponent* Part = Art::Add(Soldier, Soldier.GetCapsuleComponent(), Name);
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetOwnerNoSee(true);
		Pieces.Add(Part);
		Models.Add(Name);
	}
	Side = 255;
	GunIndex = -2;
}

void USoldierLook::Clear()
{
	for (UStaticMeshComponent* Part : Pieces)
	{
		if (Part) Part->DestroyComponent();
	}
	for (USkeletalMeshComponent* Part : Gear)
	{
		if (Part) Part->DestroyComponent();
	}
	Gear.Reset();
	if (Body) Body->DestroyComponent();
	Body = nullptr;
	Pieces.Reset();
	Models.Reset();
	Skins.Reset();
	HiddenLimbs = 0;
}

FString USoldierLook::GetReach() const
{
	double Off = 0;
	for (int32 s = 0; s < 2; ++s)
	{
		Off = FMath::Max(Off, FVector::Dist(Sent[s], Body->GetBoneLocation(s ? TEXT("hand_r") : TEXT("hand_l"))));
	}
	return FString::Printf(TEXT("%.0f/%.0f shown_off=%.0f"), Short[0], Short[1], Off);
}

void USoldierLook::Put(EPiece Piece, const FVector& At, const FQuat& Turn, const FVector& Size)
{
	Pieces[Piece]->SetWorldTransform(FTransform(Turn, At, Size));
}

void USoldierLook::Model(EPiece Piece, const TCHAR* Name)
{
	if (Models[Piece] != Name)
	{
		Models[Piece] = Name;
		Pieces[Piece]->SetStaticMesh(Art::Mesh(Name));
	}
}

void USoldierLook::Pose(AFlatlineCharacter& Soldier, float DeltaTime)
{
	if (!Body)
	{
		return;
	}
	const FAnatomy& Anatomy = Content::GetMedicalTables()->Anatomy;
	const FVisibleBody& Look = Soldier.GetMedical()->GetVisible();
	const FBodyPose& Stand = Soldier.GetPose();
	const UWeaponComponent& Weapon = *Soldier.GetWeapon();
	if (Side != Soldier.GetSide() || Person != Soldier.GetPerson())
	{
		Side = Soldier.GetSide();
		Person = Soldier.GetPerson();
		Body->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Art/Models/SK_%s_%d.SK_%s_%d"), Side == 2 ? TEXT("kiln") : TEXT("tide"), Person % 3, Side == 2 ? TEXT("kiln") : TEXT("tide"), Person % 3)));
		Body->SetAnimInstanceClass(USoldierAnim::StaticClass());
		Skins.Reset();
		for (int32 i = 0; i < NumRegions; ++i)
		{
			Skins.Add(Body->CreateDynamicMaterialInstance(i));
			Painted[i] = 0;
		}
	}

	// The hit boxes give the frame of the body.
	FTransform Boxes[NumRegions];
	double Squash = 1;
	FQuat Turn = FQuat::Identity;
	for (const FBodyVolume& Volume : Anatomy.Volumes)
	{
		if (Volume.Region)
		{
			FVector Size;
			Boxes[static_cast<int32>(*Volume.Region)] = PlaceVolume(Anatomy, Volume, Stand, Size);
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
	const bool bArmed = Look.bConscious && Weapon.HandsFree() && Index != INDEX_NONE && Index < UE_ARRAY_COUNT(GunPoints);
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
				const FTransform At = PlaceVolume(Anatomy, Volume, Other->GetPose(), Size);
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

	FTransform World[EBone::Count];
	World[EBone::Root] = FTransform(FRotator(0, Stand.Yaw, 0), Stand.Feet);
	for (int32 i = 0; i < UE_ARRAY_COUNT(SpineAt); ++i)
	{
		const double At = SpineAt[i], Angle = Bend * (0.5 - At);
		const FVector Place = Bend > 0.01 ? Hips + (Along * (FMath::Sin(Bend / 2) - FMath::Sin(Angle)) + Bulge * (FMath::Cos(Angle) - FMath::Cos(Bend / 2))) * (SpineCm / Bend) : Hips + Chord * At;
		const FVector Way = Along * FMath::Cos(Angle) + Bulge * FMath::Sin(Angle);
		World[EBone::Pelvis + i] = FTransform(FRotationMatrix::MakeFromZX(Way, Front).ToQuat() * FRotator(0, Blade * FMath::Min(1.0, At / SpineAt[3]), 0).Quaternion(), Place);
	}
	const FRotator Gaze(FMath::Clamp(Soldier.GetLookRotation().Pitch, -40.0, 40.0) * Upright - 0.55 * Stand.Bow, 0, 0);
	World[EBone::Head].SetRotation(Turn * FQuat::Slerp(Gaze.Quaternion(), FRotator(-8, 14, 12).Quaternion(), Limp));

	// ---- The gun, against the shoulder and along the line of sight ----
	const FGunPoints& Points = GunPoints[bArmed ? Index : 0];
	const bool bLong = bArmed && Weapon.GetSpec().bTwoHanded;
	const double Folded = 13 * FMath::Max(Crouch, Lying); // closer when the shoulders are not square under the head
	const FVector Grip = Soldier.GetEyeLocation() + Aim.RotateVector(bLong ? FVector(27 - Folded, 13, -17) : FVector(42 - Folded, 8, -12));
	const FQuat GunTurn = Aim.Quaternion();
	if (bArmed && GunIndex != Index)
	{
		GunIndex = Index;
		Model(Gun, Points.Name);
		Model(GunMag, *(FString(Points.Name) + TEXT("_mag")));
		Model(GunBolt, *(FString(Points.Name) + TEXT("_bolt")));
	}
	Put(Gun, Grip, GunTurn);
	Put(GunMag, Grip + GunTurn.RotateVector(Points.Mag), GunTurn);
	Put(GunBolt, Grip, GunTurn);
	Muzzle = bArmed ? Grip + GunTurn.RotateVector(Points.Muzzle) : Soldier.GetEyeLocation();

	// ---- Arms and legs ----
	const FTransform& Ribs = World[EBone::Spine3];
	const double Clock = GetWorld()->GetTimeSeconds();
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
			Hand = FMath::Lerp(Hand, Grip + GunTurn.RotateVector(s ? Points.Right : Points.Left), FMath::SmoothStep(0.f, 1.f, Hold));
		}
		if (Work > 0)
		{
			// Both hands busy around the wound, never still.
			// On the chest for CPR: both hands together, pressing down, about 110 a minute.
			const bool bPress = Patient && static_cast<Content::ECareAction>(Soldier.GetCare()->GetJob().Action) == Content::ECareAction::Cpr;
			const FVector Busy = bPress ? FVector(0, 0, -5 * FMath::Max(0.0, FMath::Sin(Clock * 11.5))) : FVector(3 * FMath::Sin(Clock * 5.1 + s * 2.2), 2.5 * FMath::Sin(Clock * 6.7 + s), 1.8 * FMath::Sin(Clock * 8.3 + s * 1.4));
			Hand = FMath::Lerp(Hand, HandGoal + Right * Way * (bPress ? 2 : 6) + Busy, FMath::SmoothStep(0.f, 1.f, Work));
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
		World[EBone::ClavicleL + Across] = FTransform(Ribs.GetRotation(), Ribs.TransformPositionNoScale(FVector(-1, 7 * Way, 15)));
		World[EBone::UpperArmL + Across] = FTransform(Art::Along(Shoulder, Elbow, Front), Shoulder);
		World[EBone::LowerArmL + Across] = FTransform(Lower, Elbow);
		World[EBone::HandL + Across] = FTransform(Lower, Elbow + (Hand - Elbow).GetSafeNormal() * WristCm);

		Sent[s] = World[EBone::HandL + Across].GetLocation();

		// Feet travel with the ground while walking; crouched, one is ahead of the other.
		const FVector Hip = World[EBone::Pelvis].TransformPositionNoScale(FVector(0, 9.5 * Way, -11));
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
		World[EBone::ThighL + Across] = FTransform(Art::Along(Hip, Knee, Toes), Hip);
		World[EBone::CalfL + Across] = FTransform(Art::Along(Knee, Foot, Toes), Knee);
		World[EBone::FootL + Across] = FTransform(Sole, Foot);
		World[EBone::BallL + Across] = FTransform(Sole * FRotator(Heel * 0.8, 0, 0).Quaternion(), Foot + Sole.RotateVector(FVector(10, 0, -4)));

		if (s == 0)
		{
			const FVector Run = HandGoal - Hand;
			Put(Strap, Hand, FRotationMatrix::MakeFromZX(Run.GetSafeNormal(UE_SMALL_NUMBER, Up), Up).ToQuat(), FVector(1, 1, FMath::Max(1.0, Run.Size())));
		}
		const FQuat Mirrored = Ribs.GetRotation();
		Put(s ? StumpArmR : StumpArmL, Shoulder, Mirrored * FRotator(0, 0, -25 * Way).Quaternion(), FVector(1, Way, 1));
		Put(s ? StumpLegR : StumpLegL, Hip, World[EBone::Pelvis].GetRotation(), FVector(1.2, 1.2 * Way, 1.2));
	}

	// ---- Hand it to the skeleton ----
	Body->SetWorldTransform(World[EBone::Root]);
	if (USoldierAnim* Anim = Cast<USoldierAnim>(Body->GetAnimInstance()))
	{
		const FReferenceSkeleton& Bones = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
		if (ensure(Bones.GetNum() == EBone::Count))
		{
			Anim->Local.SetNum(EBone::Count);
			Anim->Local[0] = FTransform::Identity;
			for (int32 i = 1; i < EBone::Count; ++i)
			{
				Anim->Local[i] = World[i].GetRelativeTransform(World[Bones.GetParentIndex(i)]);
			}
		}
	}

	// A body across your own shoulders would fill the view.
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const bool bShown = Soldier.GetHaul()->GetHauledMode() != EHaul::Carry || !Viewer || Soldier.GetHaul()->GetBearer() != Viewer->GetViewTarget();
	Paint(Soldier, bShown, bArmed);
}

void USoldierLook::Paint(AFlatlineCharacter& Soldier, bool bShown, bool bArmed)
{
	const FVisibleBody& Look = Soldier.GetMedical()->GetVisible();
	const bool bMine = Soldier.IsLocallyControlled(); // someone watching this soldier must see them
	const FLinearColor Cloth = Art::Uniform(Side);
	Body->SetVisibility(bShown);
	Body->SetOwnerNoSee(bMine);
	for (int32 i = 0; i < Gear.Num(); ++i)
	{
		Gear[i]->SetVisibility(bShown && (Soldier.GetWorn() & (1 << i)) != 0);
		Gear[i]->SetOwnerNoSee(bMine);
	}
	constexpr ERegion Limbs[] = { ERegion::ArmL, ERegion::ArmR, ERegion::LegL, ERegion::LegR };
	const FName Joints[] = { TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("thigh_l"), TEXT("thigh_r") };
	for (int32 i = 0; i < Count; ++i)
	{
		bool bPiece = bArmed;
		if (i == Strap)
		{
			bPiece = Grab > 0.5f && Soldier.GetHaul()->GetMode() == EHaul::Drag;
		}
		else if (i >= StumpArmL)
		{
			const uint8 Bit = 1 << static_cast<int32>(Limbs[i - StumpArmL]);
			bPiece = (Look.Missing & Bit) != 0;
			if (bPiece != ((HiddenLimbs & Bit) != 0))
			{
				HiddenLimbs ^= Bit;
				if (bPiece) Body->HideBoneByName(Joints[i - StumpArmL], PBO_None);
				else Body->UnHideBoneByName(Joints[i - StumpArmL]);
				Art::Paint(*Pieces[i], Cloth, FLinearColor(0, 0, 0, 0));
			}
		}
		Pieces[i]->SetVisibility(bShown && bPiece);
		Pieces[i]->SetOwnerNoSee(bMine);
	}
	for (int32 i = 0; i < Skins.Num(); ++i)
	{
		const uint8 Bit = 1 << i;
		FLinearColor State(0, 0, 0, 0);
		if (Look.Dressed & Bit) State = FLinearColor(0.62f, 0.56f, 0.42f, 0.7f);
		if (Look.Splinted & Bit) State = FLinearColor(0.1f, 0.2f, 0.5f, 0.75f);
		if (Look.Tourniquet & Bit) State = FLinearColor(0.02f, 0.02f, 0.025f, 0.8f);
		if (Look.Bleeding & Bit) State = FLinearColor(0.36f, 0.012f, 0.01f, 0.72f);
		if (Look.Arterial & Bit) State = FMath::Lerp(State, FLinearColor(0.9f, 0.02f, 0.01f, 0.9f), 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9)); // spurts with the pulse
		const FLinearColor Tint = Cloth * (Look.Disabled & Bit ? 0.45f : 1.f);
		const uint32 Key = HashCombine(GetTypeHash(State), GetTypeHash(Tint)) | 1;
		if (Skins[i] && Painted[i] != Key)
		{
			Painted[i] = Key;
			Skins[i]->SetVectorParameterValue(TEXT("Tint"), Tint);
			Skins[i]->SetVectorParameterValue(TEXT("State"), State);
		}
	}
}
