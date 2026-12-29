#include "FlatlineCharacter.h"

#include "Brain.h"
#include "Camera/CameraComponent.h"
#include "CareComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Device.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Flatline.h"
#include "FlatlineAudio.h"
#include "FlatlineHUD.h"
#include "FlatlineSettings.h"
#include "GameFramework/PlayerController.h"
#include "HaulComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"
#include "Round.h"
#include "WeaponComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr float Statures[] = { 180, 122, 180 };
	constexpr float EyeHeights[] = { 162, 105, 38 };
	constexpr float DownEyeHeight = 30;
	constexpr float EyeSpeed = 550;
	constexpr float LeanSpeed = 6.25f;      // full lean in 0.16 s
	constexpr float LieSpeed = 3.2f;
	constexpr double HistorySec = 0.6;
	constexpr double MouseRadians = 0.0025; // per count
	constexpr double StickBaseSpeed = 3.1; // radians per second
	const FVector2D AimLimit(0.112, 0.076); // free-aim bounds in radians

#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarShowOrgans(TEXT("flatline.ShowOrgans"), 0, TEXT("Draw organ volumes on every body."));
#endif
}

AFlatlineCharacter::AFlatlineCharacter(const FObjectInitializer& Init)
	: Super(Init.SetDefaultSubobjectClass<UFlatlineMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	SetNetUpdateFrequency(60);
	SetMinNetUpdateFrequency(30);
	SetNetCullDistanceSquared(FMath::Square(120000.0)); // the whole map. Revisit against bandwidth with 30 a side (U4)
	bUseControllerRotationYaw = true;
	GetCapsuleComponent()->InitCapsuleSize(40, StanceHalfHeights[0]);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->SetFieldOfView(105);

	Medical = CreateDefaultSubobject<UMedicalComponent>(TEXT("Medical"));
	Weapon = CreateDefaultSubobject<UWeaponComponent>(TEXT("Weapon"));
	Pack = CreateDefaultSubobject<UPackComponent>(TEXT("Pack"));
	Care = CreateDefaultSubobject<UCareComponent>(TEXT("Care"));
	Haul = CreateDefaultSubobject<UHaulComponent>(TEXT("Haul"));
}

void AFlatlineCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AFlatlineCharacter, RemoteStance, COND_SimulatedOnly);
	DOREPLIFETIME_CONDITION(AFlatlineCharacter, Lean, COND_SkipOwner);
	DOREPLIFETIME(AFlatlineCharacter, Side);
	DOREPLIFETIME(AFlatlineCharacter, AbsentName);
	DOREPLIFETIME(AFlatlineCharacter, AbsentSquad);
}

void AFlatlineCharacter::BeginPlay()
{
	Super::BeginPlay();
	SpawnTransform = GetActorTransform();
	Pose.Stature = Statures[0];
	Pose.Feet = GetActorLocation() - FVector(0, 0, StanceHalfHeights[0]);
	Pose.Yaw = GetActorRotation().Yaw;
	if (GetNetMode() != NM_DedicatedServer)
	{
		BuildBody();
		Weapon->BuildViewModel(Camera);
	}
}

void AFlatlineCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		RemoteStance = GetFlatlineMovement()->GetStance();
		if (bPatrol && !Controller)
		{
			const bool bRight = FMath::Fmod(GetWorld()->GetTimeSeconds(), 5.0) < 2.5;
			AddMovementInput(SpawnTransform.GetUnitAxis(EAxis::Y), bRight ? 1 : -1);
		}
	}
	if (HasAuthority())
	{
		Haul->CheckHaul();
		if (APlayerController* Player = Cast<APlayerController>(Controller); Player && Player->GetViewTarget() != this && !Player->GetViewTarget()->IsA<ADevice>())
		{
			const AFlatlineCharacter* Watched = Cast<AFlatlineCharacter>(Player->GetViewTarget());
			if (Medical->IsConscious() || !Watched || !Watched->Medical->IsConscious())
			{
				Player->SetViewTarget(this);
			}
		}
	}
	Haul->FollowBearer();
	// Nobody trips over a body that is down.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, Medical->IsConscious() && !Haul->IsHeld() ? ECR_Block : ECR_Ignore);
	UpdatePose(DeltaSeconds);
	if (HasAuthority())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		History.Add({ Now, Pose });
		while (History.Num() > 2 && History[1].Time < Now - HistorySec)
		{
			History.RemoveAt(0, EAllowShrinking::No);
		}
	}
	UpdateView(DeltaSeconds);
	UpdateBody();
}

// ---- Side ----

void AFlatlineCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	Side = AFlatlinePlayerState::SideOf(NewController->PlayerState);
	if (const AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(NewController->PlayerState))
	{
		Pack->SetRole(Player->Job);
	}
	Weapon->ResetWeapons();
	SetAbsent(FString(), FString(), 0);
}

void AFlatlineCharacter::SetAbsent(const FString& Name, const FString& Token, uint8 Squad)
{
	AbsentName = Name;
	AbsentToken = Token;
	AbsentSquad = Squad;
	AbsentSince = GetWorld()->GetTimeSeconds();
	if (IsAbsent())
	{
		// Whatever they were doing ends; the body keeps its stance.
		Care->ServerCancel();
		Haul->Release();
		Pack->StopFilling();
		GetFlatlineMovement()->bWantsSprint = false;
		GetFlatlineMovement()->StopMovementImmediately();
	}
}

bool AFlatlineCharacter::IsInRound() const
{
	const AFlatlineGameState* State = GetWorld()->GetGameState<AFlatlineGameState>();
	return State && State->bBegan;
}

bool AFlatlineCharacter::CanChooseRole() const
{
	const ABaseZone* Base = Side ? ABaseZone::Find(*GetWorld(), Side) : nullptr;
	const AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(GetPlayerState());
	return !Base || (Player && !Player->bJobChosen && FVector::Dist2D(Base->GetActorLocation(), Pose.Feet) < 2500);
}

// ---- Watching others while unconscious ----

void AFlatlineCharacter::ServerWatchNext_Implementation()
{
	APlayerController* Player = Cast<APlayerController>(Controller);
	if (!Player || Medical->IsConscious())
	{
		return;
	}
	TArray<AActor*> All = { this };
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->Medical->IsConscious() && It->Side == Side)
		{
			All.Add(*It);
		}
	}
	Player->SetViewTarget(All[(All.IndexOfByKey(Player->GetViewTarget()) + 1) % All.Num()]);
}

const AFlatlineCharacter* AFlatlineCharacter::GetWatched() const
{
	const APlayerController* Player = Cast<APlayerController>(Controller);
	const AFlatlineCharacter* Target = Player ? Cast<AFlatlineCharacter>(Player->GetViewTarget()) : nullptr;
	return Target != this ? Target : nullptr;
}

void AFlatlineCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (IsLocallyControlled())
	{
		Super::CalcCamera(DeltaTime, OutResult);
		return;
	}
	const APlayerController* Viewer = GetNetMode() == NM_DedicatedServer ? nullptr : GetWorld()->GetFirstPlayerController();
	ABrainView::Orbit(*GetWorld(), this, GetEyeLocation(), Viewer ? Viewer->GetControlRotation() : GetActorRotation(), OutResult);
}

void AFlatlineCharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	if (Medical->IsConscious() && !Haul->IsHeld())
	{
		Super::FaceRotation(NewControlRotation, DeltaTime);
	}
}

// ---- Pose ----

void AFlatlineCharacter::UpdatePose(float DeltaSeconds)
{
	const EStance Stance = GetFlatlineMovement()->GetStance();
	const FVisibleBody& Look = Medical->GetVisible();
	const int32 Index = static_cast<int32>(Stance);

	Pose.Feet = GetActorLocation() - FVector(0, 0, StanceHalfHeights[Index]);
	Pose.Yaw = GetActorRotation().Yaw;
	double LieTarget = 0;
	if (Haul->GetTable())
	{
		LieTarget = -1; // on the back
	}
	else if (!Look.bConscious)
	{
		// Someone already prone stays on their front instead of rolling through standing.
		LieTarget = Look.bFellForward || Pose.Lie > 0.5 ? 1 : -1;
	}
	else if (Haul->GetBearer())
	{
		LieTarget = Pose.Lie > 0.5 ? 1 : -1;
	}
	else if (Stance == EStance::Prone)
	{
		LieTarget = Pose.Lie < -0.5 ? -1 : 1;
	}
	Pose.Lie = FMath::FInterpConstantTo(Pose.Lie, LieTarget, DeltaSeconds, LieSpeed);
	Pose.Stature = FMath::FInterpConstantTo(Pose.Stature, static_cast<double>(Statures[Index]), DeltaSeconds, EyeSpeed);
	Pose.Lean = FMath::FInterpConstantTo(Pose.Lean, Look.bConscious && Stance != EStance::Prone ? static_cast<double>(Lean) : 0.0, DeltaSeconds, LeanSpeed);
	EyeHeight = FMath::FInterpConstantTo(EyeHeight, Look.bConscious && !Haul->IsHeld() ? EyeHeights[Index] : DownEyeHeight, DeltaSeconds, EyeSpeed);
}

FBodyPose AFlatlineCharacter::GetPoseAt(double ServerTime) const
{
	for (int32 i = History.Num() - 1; i > 0; --i)
	{
		const FPoseSample& Before = History[i - 1];
		const FPoseSample& After = History[i];
		if (ServerTime >= Before.Time)
		{
			const double Span = After.Time - Before.Time;
			return BlendPose(Before.Pose, After.Pose, Span > 0 ? FMath::Clamp((ServerTime - Before.Time) / Span, 0.0, 1.0) : 1.0);
		}
	}
	return History.IsEmpty() ? Pose : History[0].Pose;
}

void AFlatlineCharacter::OnRep_ReplicatedMovement()
{
	Super::OnRep_ReplicatedMovement();
	const double Stamp = GetReplicatedServerLastTransformUpdateTimeStamp();
	if (Stamp != ShownStamp)
	{
		ShownStamp = Stamp;
		ShownSince = GetWorld()->GetTimeSeconds();
	}
}

double AFlatlineCharacter::GetShownServerTime() const
{
	// Between updates the engine carries the body on at its last velocity, so the shown time advances too.
	return ShownStamp + GetWorld()->GetTimeSeconds() - ShownSince;
}

FVector AFlatlineCharacter::GetEyeLocation() const
{
	return Pose.Feet + FRotator(0, Pose.Yaw, 0).RotateVector(FVector(0, Pose.Lean * LeanReachCm, EyeHeight));
}

FRotator AFlatlineCharacter::GetViewRoll() const
{
	FRotator View = GetLookRotation();
	View.Roll = Pose.Lean * 8.8;
	return View;
}

FVector2D AFlatlineCharacter::GetAimOffset() const
{
	const double Shake = FMath::DegreesToRadians(Medical->GetVitals().GetPainTier().ShakeDeg);
	const double T = GetWorld()->GetTimeSeconds();
	return AimOffset + FVector2D(FMath::Sin(T * 5.3) + 0.5 * FMath::Sin(T * 11.7), FMath::Sin(T * 6.7 + 1) + 0.5 * FMath::Sin(T * 13.1)) * Shake / 1.5;
}

FVector AFlatlineCharacter::GetAimDirection() const
{
	const FVector2D Offset = GetAimOffset();
	return GetViewRoll().RotateVector(FVector(1, FMath::Tan(Offset.X), -FMath::Tan(Offset.Y)).GetSafeNormal());
}

// ---- Aim ----

void AFlatlineCharacter::Turn(FVector2D Radians)
{
	FVector2D Rest = Radians;
	if (Medical->IsConscious())
	{
		// Most of a small turn moves the weapon; the view takes over smoothly towards the bound, with no dead zone or jump.
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double Bound = AimLimit[Axis];
			const double Old = AimOffset[Axis];
			const double Angle = FMath::Asin(FMath::Clamp(Old / Bound, -1.0, 1.0)) + 0.8 * Radians[Axis] / Bound;
			AimOffset[Axis] = Bound * FMath::Sin(FMath::Clamp(Angle, -UE_DOUBLE_HALF_PI, UE_DOUBLE_HALF_PI));
			Rest[Axis] -= AimOffset[Axis] - Old;
		}
	}
	if (Controller)
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw += FMath::RadiansToDegrees(Rest.X);
		View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) - FMath::RadiansToDegrees(Rest.Y), -80.0, 80.0);
		Controller->SetControlRotation(View);
	}
}

void AFlatlineCharacter::KickAim(FVector2D Degrees)
{
	if (Controller)
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw += Degrees.X;
		View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + Degrees.Y, -80.0, 80.0);
		Controller->SetControlRotation(View);
	}
}

void AFlatlineCharacter::UpdateView(float DeltaSeconds)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	if (!Medical->IsConscious())
	{
		AimOffset = FVector2D::ZeroVector;
	}
	Suppression = FMath::Max(0.f, Suppression - DeltaSeconds * 1.6f);
	Camera->SetWorldLocationAndRotation(GetEyeLocation(), GetViewRoll());
	Camera->SetFieldOfView(UFlatlineSettings::Get().FieldOfView);

	// One visual language per source (medical-system-v1.md 7): blood loss and OXY dim and drain colour; near misses shade the edges.
	const FOwnVitals& Vitals = Medical->GetVitals();
	const FMedicalConfig& Config = Content::GetMedicalTables()->Config;
	const float Oxygen = FMath::Clamp(Vitals.Oxygen / Config.OxyBlackout, 0.0, 1.0);
	const float BloodLost = Vitals.BloodMl ? FMath::Clamp((1 - Vitals.BloodMl / Config.BloodVolumeMl) / (1 - Config.CriticalBloodFraction), 0.0, 1.0) : 0.f;
	const float Fade = Medical->IsConscious() ? FMath::Max(Oxygen, BloodLost) : 1.f;
	FPostProcessSettings& Post = Camera->PostProcessSettings;
	Post.bOverride_ColorSaturation = Post.bOverride_ColorGain = Post.bOverride_VignetteIntensity = true;
	Post.ColorSaturation = FVector4(1, 1, 1, 1 - 0.9f * Fade);
	Post.ColorGain = FVector4(1, 1, 1, Medical->IsConscious() ? 1 - 0.75f * Fade : 0.03f);
	Post.VignetteIntensity = 0.2f + 1.3f * Suppression;

	const float Speed = GetCharacterMovement()->IsMovingOnGround() ? GetVelocity().Size2D() : 0;
	StepDistance = Speed < 20 ? 0 : StepDistance + Speed * DeltaSeconds;
	if (StepDistance > FMath::Clamp(Speed * 0.29f, 65.f, 165.f))
	{
		StepDistance = 0;
		Sounds::Play(GetWorld(), Sounds::ECue::Step, FMath::FRandRange(0.92f, 1.06f));
	}
}

void AFlatlineCharacter::Suppress()
{
	Suppression = 1;
	Sounds::Play(GetWorld(), Sounds::ECue::Pass, FMath::FRandRange(0.9f, 1.1f));
}

void AFlatlineCharacter::ClientStruck_Implementation()
{
	Sounds::Play(GetWorld(), Sounds::ECue::Struck);
	Weapon->Jolt();
}

// ---- Body ----

void AFlatlineCharacter::BuildBody()
{
	for (UStaticMeshComponent* Part : BodyParts)
	{
		if (Part) Part->DestroyComponent();
	}
	if (CarriedWeapon)
	{
		CarriedWeapon->DestroyComponent();
	}
	BodyParts.Reset();
	BodyMaterials.Reset();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto MakeCube = [&]()
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetStaticMesh(Cube);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetOwnerNoSee(true);
		Part->SetupAttachment(GetCapsuleComponent());
		Part->RegisterComponent();
		return Part;
	};
	for (const FBodyVolume& Volume : Content::GetMedicalTables()->Anatomy.Volumes)
	{
		UStaticMeshComponent* Part = Volume.Region ? MakeCube() : nullptr;
		BodyParts.Add(Part);
		UMaterialInstanceDynamic* Material = Part ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		BodyMaterials.Add(Material);
		if (Part)
		{
			Part->SetMaterial(0, Material);
		}
	}
	CarriedWeapon = MakeCube();
	UMaterialInstanceDynamic* Iron = UMaterialInstanceDynamic::Create(Base, this);
	Iron->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.03f, 0.03f, 0.03f));
	CarriedWeapon->SetMaterial(0, Iron);
}

void AFlatlineCharacter::UpdateBody()
{
	const FAnatomy& Anatomy = Content::GetMedicalTables()->Anatomy;
	const FVisibleBody& Look = Medical->GetVisible();
	if (!IsLocallyControlled())
	{
		Camera->SetVisibility(false, true); // the first-person weapon would show to anyone watching this soldier
	}
	for (int32 i = 0; i < BodyParts.Num(); ++i)
	{
		FBodyVolume Volume = Anatomy.Volumes[i];
		if (Volume.Region && Look.Missing & (1 << static_cast<int32>(*Volume.Region)))
		{
			// Only a stump is left, at the joint.
			Volume.Center.Z += Volume.Size.Z * 0.42;
			Volume.Size.Z *= 0.16;
		}
		FVector Size;
		const FTransform Place = PlaceVolume(Anatomy, Volume, Pose, Size);
		if (!BodyParts[i])
		{
#if !UE_BUILD_SHIPPING
			if (CVarShowOrgans.GetValueOnGameThread() && !IsLocallyControlled())
			{
				DrawDebugBox(GetWorld(), Place.GetLocation(), Size / 2, Place.GetRotation(), Volume.Bone ? FColor::White : Volume.Artery ? FColor::Red : FColor::Cyan, false, -1, SDPG_Foreground, 0.4f);
			}
#endif
			continue;
		}
		// A body across your own shoulders would fill the view.
		BodyParts[i]->SetVisibility(Haul->GetHauledMode() != EHaul::Carry || !Haul->GetBearer()->IsLocallyControlled());
		BodyParts[i]->SetOwnerNoSee(IsLocallyControlled()); // someone watching this soldier must see them
		BodyParts[i]->SetWorldTransform(FTransform(Place.GetRotation(), Place.GetLocation(), Size / 100));

		const uint8 Bit = 1 << static_cast<int32>(*Volume.Region);
		FLinearColor Color = *Volume.Region == ERegion::Head ? FLinearColor(0.42f, 0.27f, 0.18f) : SideColor(Side);
		if (Look.Dressed & Bit) Color = FLinearColor(0.75f, 0.7f, 0.55f);
		if (Look.Splinted & Bit) Color = FLinearColor(0.1f, 0.2f, 0.5f);
		if (Look.Tourniquet & Bit) Color = FLinearColor(0.02f, 0.02f, 0.025f);
		if (Look.Bleeding & Bit) Color = FLinearColor(0.42f, 0.012f, 0.01f);
		if (Look.Arterial & Bit) Color = FMath::Lerp(Color, FLinearColor(1, 0.02f, 0.01f), 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9)); // spurts with the pulse
		if (Look.Disabled & Bit) Color *= 0.45f;
		BodyMaterials[i]->SetVectorParameterValue(TEXT("Color"), Color);
	}
	if (CarriedWeapon)
	{
		CarriedWeapon->SetOwnerNoSee(IsLocallyControlled());
		CarriedWeapon->SetVisibility(Look.bConscious && Weapon->HandsFree() && Weapon->GetIndex() != INDEX_NONE);
		const FRotator Aim(GetLookRotation().Pitch, Pose.Yaw, 0);
		const FVector Hands = GetEyeLocation() + Aim.RotateVector(FVector(45, 12, -18));
		CarriedWeapon->SetWorldTransform(FTransform(Aim, Hands, FVector(Weapon->GetSpec().bTwoHanded ? 0.85 : 0.24, 0.05, 0.09)));
	}
}

void AFlatlineCharacter::OnRep_Stance()
{
	GetFlatlineMovement()->ApplyRemoteStance(RemoteStance);
}

// ---- Range reset (development) ----

void AFlatlineCharacter::ResetSoldier()
{
	Haul->Release();
	if (Haul->GetBearer())
	{
		Haul->GetBearer()->GetHaul()->Release();
	}
	Haul->LeaveTable();
	Medical->ResetBody();
	Pack->Restock();
	Weapon->ResetWeapons();
	TeleportTo(SpawnTransform.GetLocation() - FVector(0, 0, StanceHalfHeights[0] - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), SpawnTransform.Rotator(), false, true);
}

void AFlatlineCharacter::ServerResetRange_Implementation()
{
#if !UE_BUILD_SHIPPING
	if (IsInRound() && !FParse::Param(FCommandLine::Get(), TEXT("FlatlineResets"))) // a server started for the long-range shooting test
	{
		return;
	}
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || !It->GetController())
		{
			const FVector Feet = It->GetPose().Feet;
			It->ResetSoldier();
			if (IsInRound())
			{
				// Healed on the spot: sent to the base in mid-shot, the target would be gone when the bullet arrives.
				It->ServerPlace_Implementation(*It, Feet);
			}
		}
	}
#endif
}

void AFlatlineCharacter::ServerHurt_Implementation(AFlatlineCharacter* Target, uint8 Region, float Damage, uint8 Flags)
{
#if !UE_BUILD_SHIPPING
	if (Target && Region < NumRegions)
	{
		if (Damage > 0)
		{
			FHit Hit;
			Hit.Region = static_cast<ERegion>(Region);
			Hit.Damage = Damage;
			Hit.bBone = (Flags & EHurt::Bone) != 0;
			Hit.bArtery = (Flags & EHurt::Artery) != 0;
			Hit.bBlast = (Flags & EHurt::Blast) != 0;
			Target->Medical->TakeHit(Hit, false);
		}
		if (Flags & (EHurt::Lung | EHurt::Brain))
		{
			Target->Medical->Treat([&](FPatient& Body) { Body.DamageOrgan(Flags & EHurt::Lung ? EOrgan::LungL : EOrgan::Brain, 100); });
		}
		if (Flags & EHurt::Extract)
		{
			FOrganState Brain;
			bool bOut = false;
			Target->Medical->Treat([&](FPatient& Body) { Body.Open(ERegion::Head); bOut = Body.RemoveOrgan(EOrgan::Brain, Brain); Body.Close(ERegion::Head); });
			if (bOut)
			{
				Target->Pack->DropBeside(ABrainView::Extract(*Target, Brain.Damage), true);
			}
		}
		if (Flags & EHurt::Arrest)
		{
			Target->Medical->Treat([](FPatient& Body) { Body.Arrest(); });
		}
	}
#endif
}

void AFlatlineCharacter::ServerPlace_Implementation(AFlatlineCharacter* Target, FVector Feet)
{
#if !UE_BUILD_SHIPPING
	if (Target)
	{
		Target->SetActorLocation(Feet + FVector(0, 0, Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3), false, nullptr, ETeleportType::TeleportPhysics);
		Target->Haul->ClientPutDown(Target->GetActorLocation());
	}
#endif
}

void AFlatlineCharacter::LoseLimb()
{
#if !UE_BUILD_SHIPPING
	AFlatlineCharacter* InFront = Care->FindPatient();
	AFlatlineCharacter* Target = InFront ? InFront : this;
	for (const ERegion Limb : { ERegion::LegL, ERegion::ArmR, ERegion::ArmL, ERegion::LegR })
	{
		if (!(Target->Medical->GetVisible().Missing & (1 << static_cast<int32>(Limb))))
		{
			ServerHurt(Target, static_cast<uint8>(Limb), Content::GetMedicalTables()->Config.LimbSeversAt, EHurt::Blast);
			return;
		}
	}
#endif
}

void AFlatlineCharacter::LoseBrain()
{
	AFlatlineCharacter* InFront = Care->FindPatient();
	ServerHurt(InFront ? InFront : this, static_cast<uint8>(ERegion::Head), 0, EHurt::Extract);
}

void AFlatlineCharacter::ServerReloadTables_Implementation()
{
#if !UE_BUILD_SHIPPING
	MulticastReloadTables();
#endif
}

void AFlatlineCharacter::MulticastReloadTables_Implementation()
{
#if !UE_BUILD_SHIPPING
	TArray<FString> Errors;
	const bool bOk = Content::ReloadMedicalTables(Content::GetMedicalDataDir(), Errors);
	const FString Result = bOk ? TEXT("Data tables reloaded") : TEXT("Data tables NOT reloaded, old values kept:\n") + FString::Join(Errors, TEXT("\n"));
	UE_LOG(LogFlatline, Log, TEXT("RELOAD %s"), *Result);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, bOk ? 3.f : 12.f, bOk ? FColor::Green : FColor::Orange, Result);
	}
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); bOk && It; ++It)
	{
		It->Medical->UseCurrentTables();
		if (!It->BodyParts.IsEmpty())
		{
			It->BuildBody(); // hit volumes may have changed
		}
	}
#endif
}

// ---- Input ----

AFlatlineHUD* AFlatlineCharacter::GetMenu() const
{
	const APlayerController* Player = Cast<APlayerController>(Controller);
	return Player ? Cast<AFlatlineHUD>(Player->GetHUD()) : nullptr;
}

void AFlatlineCharacter::Haulage(bool bCarry)
{
	AFlatlineCharacter* Patient = Haul->IsHauling() ? nullptr : Care->FindPatient();
	if (!Haul->IsHauling() && !Patient)
	{
		if (!bCarry && !Haul->IsHeld())
		{
			Haul->ServerLieDown();
		}
		return;
	}
	Haul->ServerHaul(Patient, bCarry ? EHaul::Carry : EHaul::Drag);
}

void AFlatlineCharacter::BuildInput()
{
	Mapping = NewObject<UInputMappingContext>(this);
	auto Action = [this](const TCHAR* Name, EInputActionValueType Type = EInputActionValueType::Boolean)
	{
		UInputAction* New = NewObject<UInputAction>(this, *FString::Printf(TEXT("IA_%s"), Name));
		New->ValueType = Type;
		Actions.Add(Name, New);
		return New;
	};
	auto Bind = [this](UInputAction* To, FKey Key, bool bNegate = false, bool bVertical = false)
	{
		FEnhancedActionKeyMapping& Map = Mapping->MapKey(To, Key);
		if (bVertical)
		{
			Map.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Mapping)); // X becomes Y
		}
		if (bNegate)
		{
			Map.Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
		}
		return &Map;
	};
	auto DeadZone = [this](FEnhancedActionKeyMapping* Map)
	{
		UInputModifierDeadZone* Zone = NewObject<UInputModifierDeadZone>(Mapping);
		Zone->LowerThreshold = 0.16f;
		Zone->UpperThreshold = 1;
		Map->Modifiers.Add(Zone);
	};

	UInputAction* Move = Action(TEXT("Move"), EInputActionValueType::Axis2D);
	Bind(Move, EKeys::W, false, true);
	Bind(Move, EKeys::S, true, true);
	Bind(Move, EKeys::D);
	Bind(Move, EKeys::A, true);
	DeadZone(Bind(Move, EKeys::Gamepad_Left2D));
	Bind(Action(TEXT("Look"), EInputActionValueType::Axis2D), EKeys::Mouse2D);
	DeadZone(Bind(Action(TEXT("LookStick"), EInputActionValueType::Axis2D), EKeys::Gamepad_Right2D));
	UInputAction* LeanAction = Action(TEXT("Lean"), EInputActionValueType::Axis1D);
	Bind(LeanAction, EKeys::E);
	Bind(LeanAction, EKeys::Q, true);
	Bind(LeanAction, EKeys::Gamepad_RightShoulder);
	Bind(LeanAction, EKeys::Gamepad_LeftShoulder, true);

	struct FButton { const TCHAR* Name; FKey Key; FKey Pad; };
	const FButton Buttons[] = {
		{ TEXT("Sprint"), EKeys::LeftShift, EKeys::Gamepad_LeftThumbstick }, { TEXT("Jump"), EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom },
		{ TEXT("Crouch"), EKeys::C, EKeys::Gamepad_FaceButton_Right }, { TEXT("Prone"), EKeys::Z, EKeys::Gamepad_FaceButton_Top },
		{ TEXT("Fire"), EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger }, { TEXT("Focus"), EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger },
		{ TEXT("Reload"), EKeys::R, EKeys::Gamepad_DPad_Left }, { TEXT("Cycle"), EKeys::F, EKeys::Gamepad_DPad_Right },
		{ TEXT("NextWeapon"), EKeys::MouseScrollDown, EKeys::Gamepad_FaceButton_Left }, { TEXT("Details"), EKeys::F3, EKeys::Gamepad_DPad_Up },
		{ TEXT("Medical"), EKeys::M, EKeys::Gamepad_DPad_Down }, { TEXT("Pack"), EKeys::I, EKeys::Gamepad_Special_Left },
		{ TEXT("Drag"), EKeys::G, EKeys::Gamepad_RightThumbstick }, { TEXT("Carry"), EKeys::H, EKeys::Invalid }, { TEXT("Device"), EKeys::T, EKeys::Invalid }, { TEXT("Map"), EKeys::N, EKeys::Invalid }, { TEXT("CloseMenu"), EKeys::BackSpace, EKeys::Invalid },
		{ TEXT("MenuUp"), EKeys::Up, EKeys::Invalid }, { TEXT("MenuDown"), EKeys::Down, EKeys::Invalid },
		{ TEXT("MenuLeft"), EKeys::Left, EKeys::Invalid }, { TEXT("MenuRight"), EKeys::Right, EKeys::Invalid }, { TEXT("MenuAccept"), EKeys::Enter, EKeys::Invalid },
		{ TEXT("ReloadTables"), EKeys::F6, EKeys::Invalid }, { TEXT("LoseLimb"), EKeys::F7, EKeys::Invalid }, { TEXT("LoseBrain"), EKeys::F8, EKeys::Invalid },
		{ TEXT("ResetRange"), EKeys::F5, EKeys::Invalid },
		{ TEXT("Weapon1"), EKeys::One, EKeys::Invalid }, { TEXT("Weapon2"), EKeys::Two, EKeys::Invalid },
		{ TEXT("Weapon3"), EKeys::Three, EKeys::Invalid }, { TEXT("Weapon4"), EKeys::Four, EKeys::Invalid } };
	for (const FButton& Button : Buttons)
	{
		UInputAction* New = Action(Button.Name);
		Bind(New, Button.Key);
		if (Button.Pad.IsValid())
		{
			Bind(New, Button.Pad);
		}
	}
}

void AFlatlineCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	if (!Mapping)
	{
		BuildInput();
	}
	UEnhancedInputComponent* In = CastChecked<UEnhancedInputComponent>(Input);
	In->BindAction(Actions[TEXT("Move")], ETriggerEvent::Triggered, this, &AFlatlineCharacter::OnMove);
	In->BindAction(Actions[TEXT("Look")], ETriggerEvent::Triggered, this, &AFlatlineCharacter::OnLook);
	In->BindAction(Actions[TEXT("LookStick")], ETriggerEvent::Triggered, this, &AFlatlineCharacter::OnLookStick);
	In->BindAction(Actions[TEXT("Lean")], ETriggerEvent::Triggered, this, &AFlatlineCharacter::OnLean);
	In->BindAction(Actions[TEXT("Lean")], ETriggerEvent::Completed, this, &AFlatlineCharacter::OnLean);
	In->BindAction(Actions[TEXT("Jump")], ETriggerEvent::Started, this, &AFlatlineCharacter::OnJumpPressed);
	In->BindAction(Actions[TEXT("Jump")], ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	In->BindAction(Actions[TEXT("Crouch")], ETriggerEvent::Started, this, &AFlatlineCharacter::OnCrouch);
	In->BindAction(Actions[TEXT("Prone")], ETriggerEvent::Started, this, &AFlatlineCharacter::OnProne);

	auto Down = [&](const TCHAR* Name, auto&& Function) { In->BindActionValueLambda(Actions[Name], ETriggerEvent::Started, [Function](const FInputActionValue&) { Function(); }); };
	auto Up = [&](const TCHAR* Name, auto&& Function) { In->BindActionValueLambda(Actions[Name], ETriggerEvent::Completed, [Function](const FInputActionValue&) { Function(); }); };
	Down(TEXT("Sprint"), [this] { GetFlatlineMovement()->bWantsSprint = true; });
	Up(TEXT("Sprint"), [this] { GetFlatlineMovement()->bWantsSprint = false; });
	// While a menu is open the same buttons drive the menu; walking stays free.
	auto Or = [this](auto&& InMenu, auto&& InGame) { return [this, InMenu, InGame] { AFlatlineHUD* Menu = GetMenu(); if (Menu && Menu->IsMenuOpen()) InMenu(*Menu); else InGame(); }; };
	auto Nav = [](int32 X, int32 Y) { return [X, Y](AFlatlineHUD& Menu) { Menu.Navigate(X, Y); }; };
	const auto Nothing = [] {};
	// Anything a soldier does while being moved gets them free first.
	auto Act = [this](auto&& Function) { return [this, Function] { Haul->Struggle(); Function(); }; };
	Down(TEXT("Fire"), Or([](AFlatlineHUD& Menu) { Menu.Click(); }, Act([this] { if (UOperatorComponent* Remote = GetRemote()) Remote->SetTrigger(true); else if (Medical->IsConscious()) Weapon->SetTrigger(true); else ServerWatchNext(); })));
	Up(TEXT("Fire"), [this] { Weapon->SetTrigger(false); if (UOperatorComponent* Remote = GetRemote()) Remote->SetTrigger(false); });
	Down(TEXT("Map"), Or([](AFlatlineHUD& Menu) { Menu.MapButton(); }, [this] { if (AFlatlineHUD* Menu = GetMenu()) Menu->MapButton(); }));
	Down(TEXT("Device"), Or([](AFlatlineHUD&) {}, Act([this] { UseDevice(); })));
	Down(TEXT("Focus"), Or([](AFlatlineHUD& Menu) { Menu.Turn(); }, Act([this] { Weapon->bFocus = true; })));
	Up(TEXT("Focus"), [this] { Weapon->bFocus = false; });
	Down(TEXT("Reload"), Or(Nav(-1, 0), Act([this] { if (UOperatorComponent* Remote = GetRemote()) Pack->ServerLoad(Remote->GetUsing()); else Weapon->HoldReload(true); })));
	Up(TEXT("Reload"), [this] { Weapon->HoldReload(false); });
	Down(TEXT("Cycle"), Or(Nav(1, 0), Act([this] { if (!GetRemote()) Weapon->Cycle(); })));
	Down(TEXT("Details"), Or(Nav(0, -1), [this] { Weapon->bShowDetails = !Weapon->bShowDetails; }));
	Down(TEXT("Medical"), Or([](AFlatlineHUD& Menu) { Menu.MedicalButton(); }, [this] { if (AFlatlineHUD* Menu = GetMenu()) Menu->OpenMedical(); }));
	Down(TEXT("Pack"), Or([](AFlatlineHUD& Menu) { Menu.PackButton(); }, [this] { if (AFlatlineHUD* Menu = GetMenu()) Menu->OpenPack(); }));
	Down(TEXT("NextWeapon"), Or([](AFlatlineHUD& Menu) { Menu.Turn(); }, Act([this] { if (!Medical->IsConscious()) UseDevice(); else Weapon->Select(Weapon->GetSlot() + 1); })));
	Down(TEXT("MenuUp"), Or(Nav(0, -1), Nothing));
	Down(TEXT("MenuDown"), Or(Nav(0, 1), Nothing));
	Down(TEXT("MenuLeft"), Or(Nav(-1, 0), Nothing));
	Down(TEXT("MenuRight"), Or(Nav(1, 0), Nothing));
	Down(TEXT("MenuAccept"), Or([](AFlatlineHUD& Menu) { Menu.Accept(); }, Nothing));
	Down(TEXT("CloseMenu"), Or([](AFlatlineHUD& Menu) { Menu.Close(); }, Nothing));
	Down(TEXT("Drag"), Act([this] { Haulage(false); }));
	Down(TEXT("Carry"), Act([this] { Haulage(true); }));
	Down(TEXT("ReloadTables"), [this] { ServerReloadTables(); });
	Down(TEXT("LoseLimb"), [this] { LoseLimb(); });
	Down(TEXT("LoseBrain"), [this] { LoseBrain(); });
	Down(TEXT("ResetRange"), [this] { ServerResetRange(); });
	for (int32 i = 0; i < 2; ++i)
	{
		Down(*FString::Printf(TEXT("Weapon%d"), i + 1), Act([this, i] { Weapon->Select(i); }));
	}
}

void AFlatlineCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	const APlayerController* Player = Cast<APlayerController>(Controller);
	UEnhancedInputLocalPlayerSubsystem* Input = Player ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
	if (Input && Mapping)
	{
		Input->ClearAllMappings();
		Input->AddMappingContext(Mapping, 0);
	}
}

UOperatorComponent* AFlatlineCharacter::GetRemote() const
{
	UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState());
	return Remote && Remote->GetUsing() ? Remote : nullptr;
}

void AFlatlineCharacter::UseDevice()
{
	UOperatorComponent* Remote = UOperatorComponent::Of(GetPlayerState());
	if (!Remote)
	{
		return;
	}
	if (!Medical->IsConscious())
	{
		Remote->ServerNext();
	}
	else if (Remote->GetUsing())
	{
		Remote->Leave();
	}
	else if (ADevice* Device = Pack->FindDevice())
	{
		Weapon->SetTrigger(false);
		Remote->ServerUse(Device);
	}
}

void AFlatlineCharacter::OnMove(const FInputActionValue& Value)
{
	if (const AFlatlineHUD* Menu = GetMenu(); Menu && Menu->IsFrontOpen())
	{
		return;
	}
	if (UOperatorComponent* Remote = GetRemote())
	{
		if (Medical->IsConscious()) Remote->Leave(); // walks away from it
		return;
	}
	Haul->Struggle();
	const FVector2D Stick = Value.Get<FVector2D>().GetClampedToMaxSize(1);
	const FRotator Heading(0, GetControlRotation().Yaw, 0);
	AddMovementInput(Heading.RotateVector(FVector(Stick.Y, Stick.X, 0)));
}

void AFlatlineCharacter::OnLook(const FInputActionValue& Value)
{
	const AFlatlineHUD* Menu = GetMenu();
	if (Menu && Menu->IsMenuOpen())
	{
		return; // the mouse is a cursor now
	}
	const UFlatlineSettings& Settings = UFlatlineSettings::Get();
	const FVector2D Counts = Value.Get<FVector2D>() * Settings.MouseSpeed * FVector2D(1, Settings.bInvertLook ? -1 : 1);
	if (UOperatorComponent* Remote = GetRemote())
	{
		Remote->Look(FMath::RadiansToDegrees(FVector2D(Counts.X, Counts.Y) * MouseRadians));
		return;
	}
	Turn(FVector2D(Counts.X, -Counts.Y) * MouseRadians);
}

void AFlatlineCharacter::OnLookStick(const FInputActionValue& Value)
{
	if (const AFlatlineHUD* Menu = GetMenu(); Menu && Menu->IsFrontOpen())
	{
		return;
	}
	const UFlatlineSettings& Settings = UFlatlineSettings::Get();
	const FVector2D Stick = Value.Get<FVector2D>() * FVector2D(1, Settings.bInvertLook ? -1 : 1);
	const double StickRadiansPerSec = StickBaseSpeed * Settings.StickSpeed;
	if (UOperatorComponent* Remote = GetRemote())
	{
		Remote->Look(FMath::RadiansToDegrees(FVector2D(Stick.X, Stick.Y) * Stick.Size() * StickRadiansPerSec * GetWorld()->GetDeltaSeconds()));
		return;
	}
	Turn(FVector2D(Stick.X, -Stick.Y) * Stick.Size() * StickRadiansPerSec * GetWorld()->GetDeltaSeconds());
}

void AFlatlineCharacter::OnLean(const FInputActionValue& Value)
{
	SetLean(static_cast<int8>(FMath::Sign(Value.Get<float>())));
}

void AFlatlineCharacter::SetLean(int8 NewLean)
{
	if (NewLean != Lean)
	{
		Haul->Struggle();
		Lean = NewLean;
		ServerSetLean(NewLean);
	}
}

void AFlatlineCharacter::ServerSetLean_Implementation(int8 NewLean)
{
	Lean = FMath::Clamp<int8>(NewLean, -1, 1);
}

void AFlatlineCharacter::OnCrouch()
{
	// B and A on a gamepad are back and accept in a menu.
	if (AFlatlineHUD* Menu = GetMenu(); Menu && Menu->IsMenuOpen())
	{
		Menu->Close();
		return;
	}
	Haul->Struggle();
	EStance& Wanted = GetFlatlineMovement()->WantedStance;
	Wanted = Wanted == EStance::Crouch ? EStance::Stand : EStance::Crouch;
}

void AFlatlineCharacter::OnProne()
{
	Haul->Struggle();
	EStance& Wanted = GetFlatlineMovement()->WantedStance;
	Wanted = Wanted == EStance::Prone ? EStance::Stand : EStance::Prone;
}

void AFlatlineCharacter::OnJumpPressed()
{
	// B and A on a gamepad are back and accept in a menu.
	if (AFlatlineHUD* Menu = GetMenu(); Menu && Menu->IsMenuOpen())
	{
		Menu->Accept();
		return;
	}
	Haul->Struggle();
	UFlatlineMovement* Movement = GetFlatlineMovement();
	if (Movement->WantedStance != EStance::Stand)
	{
		Movement->WantedStance = EStance::Stand;
	}
	else
	{
		Jump();
	}
}
