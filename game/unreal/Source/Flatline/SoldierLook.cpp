#include "SoldierLook.h"

#include "Art.h"
#include "ArtPoints.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "WeaponComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr double UpperArmCm = 30, ForearmCm = 29; // to the middle of the fist
	constexpr double ThighCm = 38, ShinCm = 36, AnkleCm = 6.5; // to the ankle, and from there to the sole
	constexpr ERegion PieceRegions[] = { ERegion::Head, ERegion::Chest, ERegion::Groin, ERegion::ArmL, ERegion::ArmR, ERegion::ArmL, ERegion::ArmR, ERegion::LegL, ERegion::LegR, ERegion::LegL, ERegion::LegR, ERegion::LegL, ERegion::LegR };
}

void USoldierLook::Build(AFlatlineCharacter& Soldier)
{
	Clear();
	const TCHAR* Names[] = { TEXT("head_tide"), TEXT("chest_tide"), TEXT("groin"), TEXT("upper_arm"), TEXT("upper_arm"), TEXT("forearm"), TEXT("forearm"), TEXT("thigh"), TEXT("thigh"), TEXT("shin"), TEXT("shin"), TEXT("boot"), TEXT("boot"), TEXT("rifle"), TEXT("rifle_mag"), TEXT("rifle_bolt") };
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
		Painted.Add(0);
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
	Pieces.Reset();
	Models.Reset();
	Painted.Reset();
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
		Painted[Piece] = 0;
	}
}

void USoldierLook::Pose(AFlatlineCharacter& Soldier, float DeltaTime)
{
	if (Pieces.IsEmpty())
	{
		return;
	}
	const FAnatomy& Anatomy = Content::GetMedicalTables()->Anatomy;
	const FVisibleBody& Look = Soldier.GetMedical()->GetVisible();
	const FBodyPose& Stand = Soldier.GetPose();
	const UWeaponComponent& Weapon = *Soldier.GetWeapon();
	if (Side != Soldier.GetSide())
	{
		Side = Soldier.GetSide();
		Model(Head, Side == 2 ? TEXT("head_kiln") : TEXT("head_tide"));
		Model(Chest, Side == 2 ? TEXT("chest_kiln") : TEXT("chest_tide"));
		Painted.Init(0, Count);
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
			Turn = Boxes[static_cast<int32>(*Volume.Region)].GetRotation();
		}
	}
	auto Box = [&](ERegion Region) -> const FTransform& { return Boxes[static_cast<int32>(Region)]; };
	auto From = [&](ERegion Region, const FVector& Offset) { return Box(Region).TransformPositionNoScale(Offset * FVector(1, 1, Squash)); };
	const FVector Front = Turn.GetForwardVector(), Right = Turn.GetRightVector(), Up = Turn.GetUpVector();
	const double Upright = 1 - FMath::Abs(Stand.Lie);
	const FRotator Gaze(FMath::Clamp(Soldier.GetLookRotation().Pitch, -40.0, 40.0) * Upright, 0, 0);
	Put(Head, Box(ERegion::Head).GetLocation(), Turn * (Look.bConscious ? Gaze.Quaternion() : FRotator(-8, 14, 12).Quaternion()));
	Put(Groin, Box(ERegion::Groin).GetLocation(), Turn, FVector(1, 1, FMath::Max(Squash, 0.8)));

	// The gun, against the shoulder and along the line of sight.
	const int32 Index = Weapon.GetIndex();
	const bool bArmed = Look.bConscious && Weapon.HandsFree() && Index != INDEX_NONE && Index < UE_ARRAY_COUNT(GunPoints);
	Hold = FMath::FInterpConstantTo(Hold, bArmed ? 1.f : 0.f, DeltaTime, 7.f);
	const FRotator Aim(Soldier.GetLookRotation().Pitch, Stand.Yaw, 0);
	const FQuat Blade = Turn * FRotator(0, 14 * Hold, 0).Quaternion(); // left shoulder towards the target
	Put(Chest, Box(ERegion::Chest).GetLocation(), Blade, FVector(1, 1, Squash));
	const FGunPoints& Points = GunPoints[bArmed ? Index : 0];
	const bool bLong = bArmed && Weapon.GetSpec().bTwoHanded;
	const FVector Grip = Soldier.GetEyeLocation() + Aim.RotateVector(bLong ? FVector(27, 13, -17) : FVector(42, 8, -12));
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

	for (int32 s = 0; s < 2; ++s)
	{
		const double Way = s ? 1 : -1;
		const ERegion Arm = s ? ERegion::ArmR : ERegion::ArmL, Leg = s ? ERegion::LegR : ERegion::LegL;
		const FVector Mirror(1, Way, 1);

		const FVector Shoulder = Box(ERegion::Chest).GetLocation() + Blade.RotateVector(FVector(-1, 25 * Way, 21 * Squash));
		FVector Hand = From(Arm, FVector(7, 0, -30));
		if (Hold > 0)
		{
			const FVector OnGun = Grip + GunTurn.RotateVector(s ? Points.Right : Points.Left);
			Hand = FMath::Lerp(Hand, OnGun, FMath::SmoothStep(0.f, 1.f, Hold));
		}
		const FVector Elbow = Art::Bend(Shoulder, Hand, UpperArmCm, ForearmCm, Right * Way * 0.7 - Up - Front * 0.25);
		const bool bArmGone = (Look.Missing & (1 << static_cast<int32>(Arm))) != 0;
		Model(s ? UpperArmR : UpperArmL, bArmGone ? TEXT("stump") : TEXT("upper_arm"));
		Put(s ? UpperArmR : UpperArmL, Shoulder, Art::Along(Shoulder, Elbow, Front), Mirror);
		Put(s ? ForearmR : ForearmL, Elbow, Art::Along(Elbow, Hand, Hold > 0.5f ? Aim.Vector() + FVector(0, 0, 1) : Front), Mirror);

		// Feet travel with the ground while walking.
		const FVector Speed = Soldier.GetVelocity() * FVector(1, 1, 0);
		if (s == 0)
		{
			Stride = FMath::Fmod(Stride + Speed.Size() * DeltaTime * UE_DOUBLE_PI / 78, UE_DOUBLE_TWO_PI);
		}
		const double Pace = FMath::Clamp(Speed.Size() / 260, 0.0, 1.0) * Upright;
		const double Phase = Stride + (s ? UE_DOUBLE_PI : 0);
		const FVector Hip = From(ERegion::Groin, FVector(0, 9.5 * Way, -7));
		FVector Foot = From(Leg, FVector((s ? -11 : 9) * Hold * (1 - Pace), -Way, -44 + AnkleCm / FMath::Max(Squash, 0.3))) + Speed.GetSafeNormal() * FMath::Sin(Phase) * 36 * Pace + FVector(0, 0, FMath::Max(0.0, FMath::Cos(Phase)) * 15 * Pace);
		if (Upright > 0.5 && Squash < 0.9)
		{
			Foot += Front * (s ? -16 : 14) * (1 - Squash) * 3; // one foot ahead when crouching
		}
		const FVector Toes = Front + Right * Way * 0.25;
		const FVector Knee = Art::Bend(Hip, Foot, ThighCm, ShinCm, Toes);
		const bool bLegGone = (Look.Missing & (1 << static_cast<int32>(Leg))) != 0;
		Model(s ? ThighR : ThighL, bLegGone ? TEXT("stump") : TEXT("thigh"));
		Put(s ? ThighR : ThighL, Hip, Art::Along(Hip, Knee, Toes), Mirror * (bLegGone ? 1.2 : 1));
		Put(s ? ShinR : ShinL, Knee, Art::Along(Knee, Foot, Toes), Mirror);
		// Level on the ground; heel up as the foot is lifted behind.
		Put(s ? FootR : FootL, Foot, FRotationMatrix::MakeFromZX(Up, Toes).ToQuat() * FRotator(-32 * Pace * FMath::Max(0.0, -FMath::Sin(Phase)), 0, 0).Quaternion(), Mirror);
		Pieces[s ? ForearmR : ForearmL]->SetHiddenInGame(bArmGone);
		Pieces[s ? ShinR : ShinL]->SetHiddenInGame(bLegGone);
		Pieces[s ? FootR : FootL]->SetHiddenInGame(bLegGone);
	}

	// A body across your own shoulders would fill the view.
	const bool bShown = Soldier.GetHaul()->GetHauledMode() != EHaul::Carry || !Soldier.GetHaul()->GetBearer()->IsLocallyControlled();
	const bool bMine = Soldier.IsLocallyControlled(); // someone watching this soldier must see them
	const FLinearColor Cloth = Art::Uniform(Side);
	for (int32 i = 0; i < Count; ++i)
	{
		Pieces[i]->SetVisibility(bShown && (i < Gun || bArmed));
		Pieces[i]->SetOwnerNoSee(bMine);
		if (i >= Gun)
		{
			continue;
		}
		const uint8 Bit = 1 << static_cast<int32>(PieceRegions[i]);
		FLinearColor State(0, 0, 0, 0);
		if (Look.Dressed & Bit) State = FLinearColor(0.62f, 0.56f, 0.42f, 0.7f);
		if (Look.Splinted & Bit) State = FLinearColor(0.1f, 0.2f, 0.5f, 0.75f);
		if (Look.Tourniquet & Bit) State = FLinearColor(0.02f, 0.02f, 0.025f, 0.8f);
		if (Look.Bleeding & Bit) State = FLinearColor(0.36f, 0.012f, 0.01f, 0.72f);
		if (Look.Arterial & Bit) State = FMath::Lerp(State, FLinearColor(0.9f, 0.02f, 0.01f, 0.9f), 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9)); // spurts with the pulse
		const FLinearColor Tint = Cloth * (Look.Disabled & Bit ? 0.45f : 1.f);
		const uint32 Key = HashCombine(GetTypeHash(State), GetTypeHash(Tint)) | 1;
		if (Painted[i] != Key)
		{
			Painted[i] = Key;
			Art::Paint(*Pieces[i], Tint, State);
		}
	}
}
