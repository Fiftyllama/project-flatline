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
	const FBodyMotion& Motion = Soldier.GetMotion();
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

	const FGunPoints& Points = GunPoints[Motion.GunIndex];
	if (Motion.bArmed && GunIndex != Motion.GunIndex)
	{
		GunIndex = Motion.GunIndex;
		Model(Gun, Points.Name);
		Model(GunMag, *(FString(Points.Name) + TEXT("_mag")));
		Model(GunBolt, *(FString(Points.Name) + TEXT("_bolt")));
	}
	Pieces[Gun]->SetWorldTransform(Motion.Gun);
	Pieces[GunMag]->SetWorldTransform(Motion.Mag);
	Pieces[GunBolt]->SetWorldTransform(Motion.Bolt);
	const FVector Run = Motion.StrapTo - Motion.StrapFrom;
	Put(Strap, Motion.StrapFrom, FRotationMatrix::MakeFromZ(Run.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat(), FVector(1, 1, FMath::Max(1.0, Run.Size())));
	for (int32 s = 0; s < 2; ++s)
	{
		const double Way = s ? 1 : -1;
		const int32 Across = s ? EBone::Side : 0;
		Put(s ? StumpArmR : StumpArmL, Motion.Bones[EBone::UpperArmL + Across].GetLocation(), Motion.Bones[EBone::Spine3].GetRotation() * FRotator(0, 0, -25 * Way).Quaternion(), FVector(1, Way, 1));
		Put(s ? StumpLegR : StumpLegL, Motion.Bones[EBone::ThighL + Across].GetLocation(), Motion.Bones[EBone::Pelvis].GetRotation(), FVector(1.2, 1.2 * Way, 1.2));
		Sent[s] = Motion.Bones[EBone::HandL + Across].GetLocation();
		Short[s] = Motion.Short[s];
	}

	Body->SetWorldTransform(Motion.Bones[EBone::Root]);
	if (USoldierAnim* Anim = Cast<USoldierAnim>(Body->GetAnimInstance()))
	{
		const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
		if (ensure(Skeleton.GetNum() == EBone::Count))
		{
			Anim->Local.SetNum(EBone::Count);
			Anim->Local[0] = FTransform::Identity;
			for (int32 i = 1; i < EBone::Count; ++i)
			{
				Anim->Local[i] = Motion.Bones[i].GetRelativeTransform(Motion.Bones[Skeleton.GetParentIndex(i)]);
			}
		}
	}

	// A body across your own shoulders would fill the view.
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const bool bShown = Soldier.GetHaul()->GetHauledMode() != EHaul::Carry || !Viewer || Soldier.GetHaul()->GetBearer() != Viewer->GetViewTarget();
	Paint(Soldier, bShown, Motion.bArmed);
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
			bPiece = Soldier.GetMotion().bStrap;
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
