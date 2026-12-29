#include "WeaponComponent.h"

#include "Art.h"
#include "ArtPoints.h"
#include "Camera/CameraComponent.h"
#include "CareComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Effects.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"
#include "Shots.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr double ServerSlackSec = 0.06;   // network jitter allowance on fire and reload timers
	constexpr double MaxOriginErrorCm = 120;
}

UWeaponComponent::UWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UWeaponComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UWeaponComponent, Shown, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UWeaponComponent, Handling, COND_SkipOwner);
}

AFlatlineCharacter* UWeaponComponent::GetCharacter() const
{
	return CastChecked<AFlatlineCharacter>(GetOwner());
}

const FPackItem& UWeaponComponent::GetGun() const
{
	return GetCharacter()->GetPack()->GetGun(Slot);
}

FPackItem& UWeaponComponent::EditGun()
{
	return GetCharacter()->GetPack()->EditGun(Slot);
}

int32 UWeaponComponent::GetIndex() const
{
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	if (!GetOwner()->HasAuthority() && !GetCharacter()->IsLocallyControlled())
	{
		return Tables.Weapons.IsValidIndex(Shown) ? Shown : INDEX_NONE;
	}
	const Content::FItemSpec* Item = Tables.Items.Find(GetGun().Item);
	return Item ? Item->Gun : INDEX_NONE;
}

const Content::FWeaponSpec& UWeaponComponent::GetSpec() const
{
	static const Content::FWeaponSpec None;
	const int32 Index = GetIndex();
	return Index == INDEX_NONE ? None : Content::GetMedicalTables()->Weapons[Index];
}

void UWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UWeaponComponent::Hold(int32 NewSlot)
{
	Slot = NewSlot;
	Sync();
}

void UWeaponComponent::Handle(EHandling Kind, double Seconds)
{
	if (GetOwner()->HasAuthority())
	{
		Handling = { Kind, Now(), static_cast<float>(Seconds) };
	}
}

void UWeaponComponent::Sync()
{
	ReloadDone = 0;
	Handle(EHandling::None, 0);
	if (GetOwner()->HasAuthority() && GetOwner()->GetNetConnection())
	{
		GetCharacter()->GetPack()->SyncGuns();
		ClientSync(Slot);
	}
}

void UWeaponComponent::ResetWeapons()
{
	ReadyTime = 0;
	Sync();
}

// ---- Shared rules ----

bool UWeaponComponent::IsReloading() const
{
	return GetWorld()->GetTimeSeconds() < ReloadDone;
}

bool UWeaponComponent::CanUse() const
{
	const UMedicalComponent* Medical = GetCharacter()->GetMedical();
	return GetIndex() != INDEX_NONE && Medical->IsConscious() && Medical->GetVitals().Arms > 0 && !Medical->GetVitals().GetPainTier().bCollapse && HandsFree();
}

bool UWeaponComponent::HandsFree() const
{
	const EHaul Load = GetCharacter()->GetHaul()->GetMode();
	return !GetCharacter()->GetCare()->IsBusy() && Load != EHaul::Carry && (Load != EHaul::Drag || !GetSpec().bTwoHanded) && !GetCharacter()->GetHaul()->IsHeld();
}

bool UWeaponComponent::Consume(double Slack)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (GetOwner()->HasAuthority())
	{
		GetCharacter()->GetPack()->StopFilling();
	}
	FPackItem& Feed = EditGun();
	if (!CanUse() || !Feed.bChambered || Now + Slack < ReadyTime || Now + Slack < ReloadDone)
	{
		return false;
	}
	Feed.bChambered = false;
	if (!GetSpec().bManualAction)
	{
		Feed.Chamber();
	}
	// Add to the previous deadline while firing continuously, so slack cannot raise the rate of fire.
	ReadyTime = FMath::Max(Now, FMath::Min(ReadyTime, Now + Slack)) + GetSpec().IntervalSec;
	return true;
}

void UWeaponComponent::BeginReload()
{
	if (!CanUse() || Now() < ReloadDone)
	{
		return;
	}
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const FOwnVitals& Vitals = GetCharacter()->GetMedical()->GetVitals();
	const bool bOneArm = Vitals.Arms < 2 || GetCharacter()->GetHaul()->IsHauling();
	if (!GetCharacter()->GetPack()->SwapMag(Slot))
	{
		return; // nothing fuller to put in
	}
	KnownUntil = 0;
	ReloadBegan = Now();
	LastChange = 0;
	ReloadDone = Now() + GetSpec().ReloadSec * FMath::Max(bOneArm ? Tables.OneArmReloadMultiplier : 1.0, Vitals.GetPainTier().Handling);
	Handle(EHandling::Reload, ReloadDone - Now());
}

double UWeaponComponent::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

// ---- Local player ----

void UWeaponComponent::SetTrigger(bool bDown)
{
	bTrigger = bDown;
	if (bDown)
	{
		Fire();
	}
}

void UWeaponComponent::Fire()
{
	AFlatlineCharacter* Character = GetCharacter();
	if (GetIndex() != INDEX_NONE && GetSpec().bManualAction && !GetGun().bChambered)
	{
		Cycle();
		return;
	}
	if (IsChecking() || !Consume(0))
	{
		return;
	}
	const Content::FWeaponSpec& Spec = GetSpec();
	const FVector Origin = Character->GetEyeLocation();
	const FVector Direction = Character->GetAimDirection();

	Recoil(Spec.Kick);
	Sounds::Play(GetWorld(), Sounds::ShotOf(GetIndex()), FMath::FRandRange(0.97f, 1.03f));
	ShowShot();

	Shots::Show(*Character, GetIndex(), Origin, Direction, GetMuzzle(), true); // leaves at once, without waiting for the server
	ServerFire(GetIndex(), Origin, Direction, GetSeenTime(Origin, Direction));

	if (Spec.bTwoHanded && Character->GetMedical()->GetVitals().Arms < 2)
	{
		const double Degrees = Content::GetMedicalTables()->OneArmRecoilDeg;
		Character->KickAim(FVector2D(FMath::FRandRange(-0.6, 0.6), FMath::FRandRange(0.7, 1.0)) * Degrees);
	}
}

double UWeaponComponent::GetSeenTime(const FVector& Origin, const FVector& Direction) const
{
	if (GetOwner()->HasAuthority())
	{
		return Now();
	}
	return Shots::SeenTime(*GetWorld(), GetOwner(), Origin, Direction);
}

void UWeaponComponent::Reload()
{
	if (!IsReloading() && CanUse())
	{
		BeginReload();
		ServerReload();
	}
}

void UWeaponComponent::Cycle()
{
	if (CanUse() && !IsReloading() && EditGun().Chamber())
	{
		BoltAt = Now();
		Handle(EHandling::Bolt, 0.6);
		bEjected = !GetSpec().bManualAction;
		Sounds::Play(GetWorld(), Sounds::ECue::BoltBack);
		ServerCycle();
	}
}

void UWeaponComponent::Select(int32 NewSlot)
{
	NewSlot = (NewSlot % 2 + 2) % 2;
	if (NewSlot != Slot && !GetCharacter()->GetPack()->GetGun(NewSlot).Item.IsNone())
	{
		Slot = NewSlot;
		Handle(EHandling::None, 0);
		ReloadDone = KnownUntil = 0; // the shot interval carries over, so switching cannot beat it
		ServerSelect(Slot);
	}
}

void UWeaponComponent::HoldReload(bool bDown)
{
	const bool bTap = !bDown && ReloadHeld > 0 && !IsChecking();
	ReloadHeld = bDown && CanUse() && !IsReloading() ? Now() : 0;
	if (bTap)
	{
		Reload();
	}
}

// ---- Server ----

void UWeaponComponent::ServerFire_Implementation(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double SeenTime)
{
	const AFlatlineCharacter* Character = GetCharacter();
	const FVector Eye = Character->GetEyeLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineMuzzle), false, Character);
	const bool bPlausible = Weapon == GetIndex() && GetIndex() != INDEX_NONE && Direction.IsNormalized() && FVector::DistSquared(Eye, Origin) < FMath::Square(MaxOriginErrorCm)
		&& !GetWorld()->LineTraceTestByChannel(Eye, Origin, ECC_Visibility, Params);
	// A remote client already spent the round locally; on a listen host the client call has done it on this same object.
	if (!bPlausible || (!Character->IsLocallyControlled() && !Consume(ServerSlackSec)))
	{
		UE_LOG(LogFlatline, Verbose, TEXT("Refused a shot from %s"), *Character->GetName());
		Sync();
		return;
	}
	Shots::Fire(*GetCharacter(), Weapon, Origin, Direction, SeenTime, [Mine = TWeakObjectPtr<UWeaponComponent>(this)]
	{
		if (Mine.IsValid())
		{
			Mine->ClientConfirmHit();
		}
	});
	MulticastShot(Weapon, Origin, Direction);
}

void UWeaponComponent::ServerReload_Implementation()
{
	if (!GetCharacter()->IsLocallyControlled())
	{
		if (Now() + ServerSlackSec >= ReloadDone)
		{
			ReloadDone = 0;
		}
		BeginReload();
		GetCharacter()->GetPack()->SyncGuns(); // it may have picked another magazine than the client did
	}
}

void UWeaponComponent::ServerCycle_Implementation()
{
	if (!GetCharacter()->IsLocallyControlled() && CanUse() && EditGun().Chamber())
	{
		Handle(EHandling::Bolt, 0.6);
	}
}

void UWeaponComponent::ServerSelect_Implementation(uint8 NewSlot)
{
	if (!GetCharacter()->IsLocallyControlled() && NewSlot < 2 && NewSlot != Slot)
	{
		Slot = NewSlot;
		ReloadDone = 0;
		Handle(EHandling::None, 0);
	}
}

// ---- Feedback ----

void UWeaponComponent::ClientSync_Implementation(uint8 NewSlot)
{
	if (!GetOwner()->HasAuthority())
	{
		Slot = NewSlot;
		ReadyTime = ReloadDone = KnownUntil = 0;
	}
}

void UWeaponComponent::ClientConfirmHit_Implementation()
{
	Confirm = 1;
	Sounds::Play(GetWorld(), Sounds::ECue::Confirm);
}

void UWeaponComponent::MulticastShot_Implementation(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction)
{
	if (!GetCharacter()->IsLocallyControlled())
	{
		const FVector Muzzle = GetCharacter()->GetShownMuzzle();
		Shots::Hear(*GetWorld(), Weapon, Origin, Direction, Muzzle);
		Shots::Show(*GetCharacter(), Weapon, Origin, Direction, Muzzle, false);
	}
}

// ---- View model ----

namespace
{
	enum EView { ViewGun, ViewMag, ViewBolt, ViewHandL, ViewHandR };
	/** Rises from 0 to 1 between two moments of a movement. */
	float Between(float Now, float From, float To) { return FMath::SmoothStep(From, To, Now); }
}

void UWeaponComponent::BuildViewModel(UCameraComponent* Camera)
{
	for (const TCHAR* Name : { TEXT("rifle"), TEXT("rifle_mag"), TEXT("rifle_bolt"), TEXT("view_arm"), TEXT("view_arm") })
	{
		UStaticMeshComponent* Part = Art::Add(*GetOwner(), Camera, Name);
		Part->SetCastShadow(false);
		Part->SetOnlyOwnerSee(true);
		ViewParts.Add(Part);
	}
	ViewIndex = INDEX_NONE;
}

void UWeaponComponent::FSpring::Step(float DeltaTime, float Stiffness, float Damping)
{
	// In small steps, so a slow frame cannot make it swing wildly.
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0; Left -= 0.004f)
	{
		const float Dt = FMath::Min(Left, 0.004f);
		Speed += (At * -Stiffness - Speed * Damping) * Dt;
		At += Speed * Dt;
	}
}

void UWeaponComponent::Recoil(float Strength)
{
	const float Steady = FMath::Lerp(1.f, 0.72f, Focus);
	auto Any = [](float Most) { return FMath::FRandRange(-Most, Most); };
	Push.Speed += FVector(-185, Any(16), 16) * Strength * Steady;
	Twist.Speed += FVector(66, Any(26), Any(150)) * Strength * Steady; // pitch, yaw, roll
	Punch.Speed += FVector(30, Any(10), Any(26)) * Strength;
}

void UWeaponComponent::Jolt()
{
	Push.Speed += FMath::VRand() * 130;
	Twist.Speed += FVector(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-240.f, 240.f));
	Punch.Speed += FVector(FMath::FRandRange(-75.f, 75.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-110.f, 110.f));
}

FVector UWeaponComponent::GetMuzzle() const
{
	const int32 Index = GetIndex();
	return ViewParts.IsEmpty() || Index == INDEX_NONE || Index >= UE_ARRAY_COUNT(GunPoints) ? GetCharacter()->GetEyeLocation() : ViewParts[ViewGun]->GetComponentTransform().TransformPosition(GunPoints[Index].Muzzle);
}

void UWeaponComponent::ShowShot()
{
	UFlatlineEffects* Effects = UFlatlineEffects::Get(*GetWorld());
	const int32 Index = GetIndex();
	if (!Effects || ViewParts.IsEmpty() || Index >= UE_ARRAY_COUNT(GunPoints))
	{
		return;
	}
	const AFlatlineCharacter* Character = GetCharacter();
	Effects->Muzzle(GetMuzzle(), Character->GetAimDirection(), FMath::Clamp(GetSpec().Kick, 0.55f, 1.3f), true);
	if (!GetSpec().bManualAction)
	{
		BoltAt = Now();
		EjectCase();
	}
}

void UWeaponComponent::EjectCase()
{
	UFlatlineEffects* Effects = UFlatlineEffects::Get(*GetWorld());
	const int32 Index = GetIndex();
	if (Effects && !ViewParts.IsEmpty() && Index != INDEX_NONE && Index < UE_ARRAY_COUNT(GunPoints))
	{
		const FTransform Gun = ViewParts[ViewGun]->GetComponentTransform();
		const FVector Fling = Gun.TransformVector(FVector(FMath::FRandRange(-70.f, 20.f), FMath::FRandRange(190.f, 290.f), FMath::FRandRange(130.f, 220.f)));
		Effects->Case(Gun.TransformPosition(GunPoints[Index].Eject), Gun.GetRotation(), Fling + GetOwner()->GetVelocity(), GetSpec().RangeCm > 30000 ? 1.5f : 0.8f);
	}
}

void UWeaponComponent::ShowView(float DeltaTime)
{
	const AFlatlineCharacter* Character = GetCharacter();
	const int32 Index = GetIndex();
	const uint32 Missing = Character->GetMedical()->GetVisible().Missing;
	const bool bShown = Index != INDEX_NONE && Index < UE_ARRAY_COUNT(GunPoints) && Character->GetMedical()->IsConscious() && HandsFree();
	for (int32 i = 0; i < ViewParts.Num(); ++i)
	{
		const bool bGone = (i == ViewHandL && Missing & (1 << static_cast<int32>(ERegion::ArmL))) || (i == ViewHandR && Missing & (1 << static_cast<int32>(ERegion::ArmR)));
		ViewParts[i]->SetVisibility(bShown && !bGone);
	}
	Push.Step(DeltaTime, 230, 19);
	Twist.Step(DeltaTime, 210, 17);
	Punch.Step(DeltaTime, 320, 24);
	if (!bShown)
	{
		ViewIndex = INDEX_NONE;
		return;
	}
	const FGunPoints& Points = GunPoints[Index];
	if (ViewIndex != Index)
	{
		ViewIndex = Index;
		Raised = 0;
		ViewParts[ViewGun]->SetStaticMesh(Art::Mesh(Points.Name));
		ViewParts[ViewMag]->SetStaticMesh(Art::Mesh(*(FString(Points.Name) + TEXT("_mag"))));
		ViewParts[ViewBolt]->SetStaticMesh(Art::Mesh(*(FString(Points.Name) + TEXT("_bolt"))));
		Art::Paint(*ViewParts[ViewHandL], Art::Uniform(Character->GetSide()));
		Art::Paint(*ViewParts[ViewHandR], Art::Uniform(Character->GetSide()));
	}
	Raised = FMath::Min(1.f, Raised + DeltaTime * 3.6f);
	const bool bLong = GetSpec().bTwoHanded, bManual = GetSpec().bManualAction;

	// A magazine change: out, away, in, and the bolt.
	const float Change = IsReloading() ? static_cast<float>(FMath::Clamp((Now() - ReloadBegan) / FMath::Max(ReloadDone - ReloadBegan, 0.01), 0.0, 1.0)) : 1;
	auto Passed = [&](float Moment) { return Change >= Moment && LastChange < Moment; };
	if (Passed(0.14f)) Sounds::Play(GetWorld(), Sounds::ECue::MagOut);
	if (Passed(0.66f)) { Sounds::Play(GetWorld(), Sounds::ECue::MagIn); Push.Speed += FVector(8, 0, 55); }
	if (Passed(0.84f)) { Sounds::Play(GetWorld(), Sounds::ECue::BoltBack); Push.Speed += FVector(-40, 0, 0); }
	if (Passed(0.93f)) { Sounds::Play(GetWorld(), Sounds::ECue::BoltForward); Push.Speed += FVector(45, 0, 0); }
	LastChange = Change;
	const float Busy = Change < 1 ? Between(Change, 0, 0.12f) * (1 - Between(Change, 0.86f, 1)) : 0;
	const float MagGone = Change < 1 ? Between(Change, 0.12f, 0.32f) * (1 - Between(Change, 0.46f, 0.67f)) : 0;
	const FVector MagAt = Points.Mag + FVector(-6, -5, -30) * MagGone;

	// The bolt: by itself, or worked by hand.
	const float Since = static_cast<float>(Now() - BoltAt);
	float Back = 0, Lift = 0;
	if (Change < 1)
	{
		Back = Between(Change, 0.8f, 0.86f) * (1 - Between(Change, 0.9f, 0.94f));
		Lift = bManual ? Between(Change, 0.75f, 0.8f) * (1 - Between(Change, 0.94f, 0.99f)) : 0;
	}
	else if (bManual)
	{
		Lift = Between(Since, 0, 0.1f) * (1 - Between(Since, 0.42f, 0.52f));
		Back = Between(Since, 0.1f, 0.22f) * (1 - Between(Since, 0.27f, 0.42f));
		if (Since >= 0.21f && !bEjected)
		{
			bEjected = true;
			EjectCase();
		}
	}
	else
	{
		Back = FMath::Max(FMath::Min(Since / 0.018f, 1.f) * (1 - FMath::Clamp((Since - 0.025f) / 0.045f, 0.f, 1.f)), GetGun().bChambered ? 0.f : 1.f);
	}

	const float Speed = Character->GetVelocity().Size2D() / 100;
	Stride += Speed * DeltaTime * 2.3f;
	const float Sway = FMath::Min(Speed / 5, 1.f) * (1 - 0.85f * Focus);
	// Heavy things lag behind a turn.
	const FRotator View = Character->GetLookRotation();
	const FRotator Turned = (View - LastView).GetNormalized();
	LastView = View;
	Lag = FMath::Vector2DInterpTo(Lag + FVector2D(Turned.Yaw, Turned.Pitch) * 0.22, FVector2D::ZeroVector, DeltaTime, 11).ClampAxes(-3.5, 3.5);

	const FVector Hip = bLong ? FVector(25, 13, -15.5) : FVector(34, 11, -12);
	const FVector Sighted(bLong ? 17 : 36, 0, -Points.Sight);
	const bool bLook = IsChecking();
	FVector Place = FMath::Lerp(Hip, Sighted, FMath::SmoothStep(0.f, 1.f, Focus));
	Place.X += Points.Ahead;
	Place += FVector(0, FMath::Sin(Stride) * 0.9f * Sway - Lag.X * 0.25, -FMath::Abs(FMath::Cos(Stride)) * 0.9f * Sway - Lag.Y * 0.2 - 22 * (1 - Between(Raised, 0, 1)));
	Place += Push.At + FVector(-3, -5, bLong ? -1 : 3) * Busy + FVector(-4, -5, 3) * (bLook ? 1 : 0) + (bManual ? FVector(-1, -1.5, -2) * Lift * (Change < 1 ? 0 : 1) : FVector::ZeroVector);
	const FVector2D Offset = Character->GetAimOffset();
	const FQuat Aim = FRotator(-FMath::RadiansToDegrees(Offset.Y), FMath::RadiansToDegrees(Offset.X), 0).Quaternion();
	const FQuat Tilt = FRotator(Twist.At.X + 13 * Busy + (bLook ? 24 : 0) - 34 * (1 - Between(Raised, 0, 1)) - Lag.Y * 0.8, Twist.At.Y - 7 * Busy - Lag.X * 0.9, Twist.At.Z - 26 * Busy - (bLook ? 38 : 0) - Lag.X * 1.2 + (bManual && Change >= 1 ? -9 * Lift : 0) + FMath::Sin(Stride) * 1.4 * Sway).Quaternion();
	const FTransform Gun(Aim * Tilt, Aim.RotateVector(Place));
	auto On = [&](const FVector& Point) { return Gun.TransformPosition(Point); };
	ViewParts[ViewGun]->SetRelativeTransform(Gun);
	ViewParts[ViewMag]->SetRelativeTransform(FTransform(Gun.GetRotation() * FRotator(18 * MagGone, 0, -20 * MagGone).Quaternion(), On(MagAt)));
	// A hand-worked bolt turns about its own middle, which lies above the grip.
	const FQuat Roll = FRotator(0, 0, -62 * Lift).Quaternion();
	const FVector Axis(0, 0, 2.2);
	ViewParts[ViewBolt]->SetRelativeTransform(FTransform(Gun.GetRotation() * Roll, On(FVector(-Points.BoltRun * Back, 0, 0) + Axis - Roll.RotateVector(Axis))));

	// Hands: on the gun, on the magazine, or on the bolt.
	const float ToMag = Change < 1 ? Between(Change, 0.02f, 0.12f) * (1 - Between(Change, 0.68f, 0.8f)) : 0;
	const FVector LeftAt = On(FMath::Lerp(Points.Left, MagAt + FVector(0, -1.5, -8), ToMag));
	const float ToBolt = bManual ? (Change < 1 ? Between(Change, 0.7f, 0.77f) * (1 - Between(Change, 0.95f, 1)) : FMath::Min(1.f, Since / 0.06f) * (1 - Between(Since, 0.5f, 0.62f))) : 0;
	const FVector RightAt = On(FMath::Lerp(Points.Right, FVector(-3 - Points.BoltRun * Back, 5.5, 0.5 + 3.5 * Lift), ToBolt));
	auto Arm = [&](EView Which, const FVector& Hand, const FVector& Elbow, float RollDeg)
	{
		const FVector Way = (Hand - Elbow).GetSafeNormal();
		FRotator Turn = Way.Rotation();
		Turn.Roll = RollDeg;
		ViewParts[Which]->SetRelativeTransform(FTransform(Turn.Quaternion(), Hand - Way * 3.5));
	};
	Arm(ViewHandL, LeftAt, FVector(4, bLong ? -17 : -15, -34), 12);
	Arm(ViewHandR, RightAt, FVector(-8, 27, -34), -75);
}

void UWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AFlatlineCharacter* Character = GetCharacter();
	const int32 Index = GetIndex();
	if (GetOwner()->HasAuthority())
	{
		Shown = Index == INDEX_NONE ? 255 : Index;
	}
	if (!Character->IsLocallyControlled())
	{
		return;
	}
	if (IsChecking() && (!CanUse() || IsReloading()))
	{
		ReloadHeld = 0;
	}
	if (ReloadHeld > 0 && Now() > ReloadHeld + LookSec)
	{
		KnownUntil = Now() + KnowSec;
	}
	if (bTrigger && GetSpec().bAutomatic)
	{
		Fire();
	}
	const float ArmsLost = 2 - Character->GetMedical()->GetVitals().Arms;
	Confirm = FMath::Max(0.f, Confirm - DeltaTime / 0.18f);
	Focus = FMath::FInterpConstantTo(Focus, bFocus && !IsReloading() ? 1.f : 0.f, DeltaTime, 6 / FMath::Max(1 + ArmsLost, static_cast<float>(Character->GetMedical()->GetVitals().GetPainTier().Handling)));
	if (!ViewParts.IsEmpty())
	{
		ShowView(DeltaTime);
	}
}
