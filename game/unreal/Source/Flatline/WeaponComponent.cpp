#include "WeaponComponent.h"

#include "Camera/CameraComponent.h"
#include "CareComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr double MaxRewindSec = 0.35;
	constexpr double ServerSlackSec = 0.06;   // network jitter allowance on fire and reload timers
	constexpr double MaxOriginErrorCm = 120;
	constexpr double NearMissCm = 150;

	TAutoConsoleVariable<int32> CVarLagCompensation(TEXT("flatline.LagCompensation"), 1, TEXT("Rewind targets to what the shooter saw."), ECVF_Cheat);
}

bool FWeaponFeed::Chamber()
{
	if (bChambered || Rounds == 0)
	{
		return false;
	}
	--Rounds;
	bChambered = true;
	return true;
}

UWeaponComponent::UWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UWeaponComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UWeaponComponent, Index, COND_SkipOwner);
}

AFlatlineCharacter* UWeaponComponent::GetCharacter() const
{
	return CastChecked<AFlatlineCharacter>(GetOwner());
}

const Content::FWeaponSpec& UWeaponComponent::GetSpec() const
{
	return Content::GetMedicalTables()->Weapons[Index];
}

void UWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	Feeds.Reset();
	for (const Content::FWeaponSpec& Spec : Content::GetMedicalTables()->Weapons)
	{
		FWeaponFeed& Feed = Feeds.AddDefaulted_GetRef();
		Feed.Rounds = Spec.Magazine - 1; // one is in the chamber
		Feed.Spare = Spec.Magazine;
	}
}

void UWeaponComponent::ResetWeapons()
{
	for (int32 i = 0; i < Feeds.Num(); ++i)
	{
		const int32 Magazine = Content::GetMedicalTables()->Weapons[i].Magazine;
		Feeds[i].Rounds = Magazine - 1;
		Feeds[i].Spare = Magazine;
		Feeds[i].bChambered = true;
	}
	ReadyTime = ReloadDone = 0;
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
	return Feeds.IsValidIndex(Index) && Medical->IsConscious() && Medical->GetVitals().Arms > 0 && !Medical->GetVitals().GetPainTier().bCollapse && HandsFree();
}

bool UWeaponComponent::HandsFree() const
{
	const EHaul Load = GetCharacter()->GetHaul()->GetMode();
	return !GetCharacter()->GetCare()->IsBusy() && Load != EHaul::Carry && (Load != EHaul::Drag || !GetSpec().bTwoHanded) && !GetCharacter()->GetHaul()->IsHeld();
}

bool UWeaponComponent::Consume(double Slack)
{
	const double Now = GetWorld()->GetTimeSeconds();
	FWeaponFeed& Feed = Feeds[Index];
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
	Swap(Feeds[Index].Rounds, Feeds[Index].Spare);
	ReloadDone = Now() + GetSpec().ReloadSec * FMath::Max(bOneArm ? Tables.OneArmReloadMultiplier : 1.0, Vitals.GetPainTier().Handling);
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
	if (GetSpec().bManualAction && !GetFeed().bChambered)
	{
		Cycle();
		return;
	}
	if (!Consume(0))
	{
		return;
	}
	const Content::FWeaponSpec& Spec = GetSpec();
	const FVector Origin = Character->GetEyeLocation();
	const FVector Direction = Character->GetAimDirection();

	Kick = Spec.Kick;
	Sounds::Play(GetWorld(), Sounds::ECue::Shot, Spec.Pitch);
	Sounds::Play(GetWorld(), Sounds::ECue::Snap, Spec.Pitch);
	Sounds::Play(GetWorld(), Sounds::ECue::Tail);

	ServerFire(Index, Origin, Direction, GetSeenTime(Origin, Direction));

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
	// Each body on screen is shown at its own moment, so use the one closest to the line of fire.
	const AFlatlineCharacter* Target = nullptr;
	double Best = 0.9;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const double Alignment = FVector::DotProduct(Direction, (It->GetActorLocation() - Origin).GetSafeNormal());
		if (*It != GetOwner() && Alignment > Best)
		{
			Best = Alignment;
			Target = *It;
		}
	}
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return Target ? Target->GetShownServerTime() : GameState ? GameState->GetServerWorldTimeSeconds() : 0;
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
	if (CanUse() && !IsReloading() && Feeds[Index].Chamber())
	{
		ServerCycle();
	}
}

void UWeaponComponent::Select(int32 NewIndex)
{
	const int32 Count = Feeds.Num();
	if (Count == 0)
	{
		return; // play has not begun yet
	}
	NewIndex = (NewIndex % Count + Count) % Count;
	if (NewIndex != Index)
	{
		Index = NewIndex;
		ReloadDone = 0; // the shot interval carries over, so switching cannot beat it
		ServerSelect(Index);
	}
}

// ---- Server ----

void UWeaponComponent::ServerFire_Implementation(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double SeenTime)
{
	const AFlatlineCharacter* Character = GetCharacter();
	const FVector Eye = Character->GetEyeLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineMuzzle), false, Character);
	const bool bPlausible = Weapon == Index && Direction.IsNormalized() && FVector::DistSquared(Eye, Origin) < FMath::Square(MaxOriginErrorCm)
		&& !GetWorld()->LineTraceTestByChannel(Eye, Origin, ECC_Visibility, Params);
	// A remote client already spent the round locally; on a listen host the client call has done it on this same object.
	if (!bPlausible || (!Character->IsLocallyControlled() && !Consume(ServerSlackSec)))
	{
		UE_LOG(LogFlatline, Verbose, TEXT("Refused a shot from %s"), *Character->GetName());
		Sync();
		return;
	}
	Resolve(Origin, Direction, SeenTime);
}

void UWeaponComponent::Resolve(const FVector& Origin, const FVector& Direction, double SeenTime)
{
	AFlatlineCharacter* Shooter = GetCharacter();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const FVector End = Origin + Direction * GetSpec().RangeCm;

	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineShot), false, Shooter);
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params);
	double Best = bWall ? Wall.Time : 1;

	const double ServerNow = Now();
	const double When = CVarLagCompensation.GetValueOnGameThread() ? FMath::Clamp(SeenTime, ServerNow - MaxRewindSec, ServerNow) : ServerNow;
	AFlatlineCharacter* Victim = nullptr;
	FBodyHit BodyHit;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Shooter)
		{
			continue;
		}
		const TOptional<FBodyHit> Hit = TraceBody(Tables.Anatomy, It->GetPoseAt(When), Origin, End, It->GetMedical()->GetVisible().Missing);
		if (Hit && Hit->Time < Best)
		{
			Best = Hit->Time;
			BodyHit = *Hit;
			Victim = *It;
		}
	}

	if (Victim)
	{
		const FImpactProfile& Impact = GetSpec().Impact;
		FHit Hit;
		Hit.Region = BodyHit.Region;
		Hit.Damage = Impact.Brute;
		Hit.Organ = BodyHit.Organ;
		Hit.bBone = BodyHit.bBone;
		Hit.bArtery = BodyHit.bArtery;
		Hit.Profile = Impact;
		const bool bFromBehind = FVector::DotProduct(Direction, Victim->GetActorForwardVector()) > 0;
		Victim->GetMedical()->TakeHit(Hit, bFromBehind);
		Victim->ClientStruck();
		ClientConfirmHit();
	}
	UE_LOG(LogFlatline, Log, TEXT("SHOT shooter=%s victim=%s region=%d organ=%d bone=%d artery=%d rewind_ms=%.0f"), *Shooter->GetName(), Victim ? *Victim->GetName() : TEXT("none"),
		Victim ? static_cast<int32>(BodyHit.Region) : -1, Victim && BodyHit.Organ ? static_cast<int32>(*BodyHit.Organ) : -1, BodyHit.bBone, BodyHit.bArtery, (ServerNow - When) * 1000);
	MulticastShot(Index, Origin, FMath::Lerp(Origin, End, Best), bWall && !Victim, Victim);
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
	}
}

void UWeaponComponent::ServerCycle_Implementation()
{
	if (!GetCharacter()->IsLocallyControlled() && CanUse())
	{
		Feeds[Index].Chamber();
	}
}

void UWeaponComponent::ServerSelect_Implementation(uint8 NewIndex)
{
	if (!GetCharacter()->IsLocallyControlled() && Feeds.IsValidIndex(NewIndex) && NewIndex != Index)
	{
		Index = NewIndex;
		ReloadDone = 0;
	}
}

// ---- Feedback ----

void UWeaponComponent::ClientSync_Implementation(uint8 NewIndex, const TArray<FWeaponFeed>& NewFeeds)
{
	if (!GetOwner()->HasAuthority())
	{
		Index = NewIndex;
		Feeds = NewFeeds;
		ReadyTime = ReloadDone = 0;
	}
}

void UWeaponComponent::ClientConfirmHit_Implementation()
{
	Confirm = 1;
	Sounds::Play(GetWorld(), Sounds::ECue::Confirm);
}

void UWeaponComponent::MulticastShot_Implementation(uint8 Weapon, FVector_NetQuantize Start, FVector_NetQuantize End, bool bSurface, AFlatlineCharacter* Victim)
{
	UWorld* World = GetWorld();
	if (World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const AFlatlineCharacter* Shooter = GetCharacter();
	if (!Shooter->IsLocallyControlled())
	{
		const float Pitch = Content::GetMedicalTables()->Weapons[Weapon].Pitch;
		Sounds::PlayAt(World, Sounds::ECue::Shot, Start, Pitch);
		Sounds::PlayAt(World, Sounds::ECue::Tail, Start);

		const APlayerController* Player = World->GetFirstPlayerController();
		AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
		if (Me && Me != Victim && FMath::PointDistToSegment(Me->GetEyeLocation(), Start, End) < NearMissCm)
		{
			Me->Suppress();
		}
	}
	if (bSurface)
	{
		Sounds::PlayAt(World, Sounds::ECue::Surface, End, FMath::FRandRange(0.9f, 1.1f));
		AStaticMeshActor* Mark = World->SpawnActor<AStaticMeshActor>(End, FRotator::ZeroRotator);
		Mark->SetMobility(EComponentMobility::Movable);
		Mark->SetActorEnableCollision(false);
		Mark->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		Mark->GetStaticMeshComponent()->SetCastShadow(false);
		UMaterialInstanceDynamic* Dark = Mark->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0);
		Dark->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.01f, 0.01f, 0.01f));
		Mark->SetActorScale3D(FVector(0.05));
		Mark->SetLifeSpan(12);
	}
}

// ---- View model ----

void UWeaponComponent::BuildViewModel(UCameraComponent* Camera)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const FLinearColor Colors[] = { FLinearColor(0.035f, 0.037f, 0.04f), FLinearColor(0.02f, 0.02f, 0.022f), FLinearColor(0.12f, 0.065f, 0.03f), FLinearColor(0.6f, 0.35f, 0.1f) };
	for (const FLinearColor& Color : Colors) // receiver, barrel, grip or stock, front sight
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
		Part->SetStaticMesh(Cube);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetOnlyOwnerSee(true);
		Part->SetupAttachment(Camera);
		Part->RegisterComponent();
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Part->SetMaterial(0, Material);
		ViewParts.Add(Part);
	}
}

void UWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AFlatlineCharacter* Character = GetCharacter();
	if (!Character->IsLocallyControlled())
	{
		return;
	}
	if (bTrigger && GetSpec().bAutomatic)
	{
		Fire();
	}
	const float ArmsLost = 2 - Character->GetMedical()->GetVitals().Arms;
	Confirm = FMath::Max(0.f, Confirm - DeltaTime / 0.18f);
	Focus = FMath::FInterpConstantTo(Focus, bFocus && !IsReloading() ? 1.f : 0.f, DeltaTime, 6 / FMath::Max(1 + ArmsLost, static_cast<float>(Character->GetMedical()->GetVitals().GetPainTier().Handling)));
	Kick = FMath::FInterpConstantTo(Kick, 0.f, DeltaTime, 4.3f / (1 + 0.5f * ArmsLost));
	if (ViewParts.IsEmpty())
	{
		return;
	}

	const float Speed = Character->GetVelocity().Size2D() / 100;
	Stride += Speed * DeltaTime * 2.3f;
	const float Sway = FMath::Min(Speed / 5, 1.f) * (1 - Focus);
	const float Punch = Kick * Kick;
	FVector Place = FMath::Lerp(FVector(34, 15, -17), FVector(36, 0, GetSpec().bTwoHanded ? -7.5 : -4.7), Focus);
	Place += FVector(-3.2f * Punch, FMath::Sin(Stride) * 0.9f * Sway, -FMath::Abs(FMath::Cos(Stride)) * 0.8f * Sway - (IsReloading() ? 14 : 0));
	const FVector2D Offset = Character->GetAimOffset();
	const FQuat Aim = FRotator(-FMath::RadiansToDegrees(Offset.Y), FMath::RadiansToDegrees(Offset.X), 0).Quaternion();
	const FQuat Tilt = FRotator(2.2f * Punch + (IsReloading() ? -25 : 0), 0, 0).Quaternion();

	struct FPart { FVector At, Size; };
	const bool bLong = GetSpec().bTwoHanded;
	const float Barrel = Index == 1 ? 46 : Index == 2 ? 16 : 38;
	const float Bulk = Index == 3 ? 7 : 4.5f;
	const FPart Parts[] = {
		{ FVector(0, 0, 0), bLong ? FVector(26, Bulk, 7) : FVector(17, 3.2, 4) },
		{ bLong ? FVector(13 + Barrel / 2, 0, 1) : FVector(10, 0, 0.6), bLong ? FVector(Barrel, 2, 2) : FVector(4, 1.6, 1.6) },
		{ bLong ? FVector(-4, 0, -7) : FVector(-5, 0, -6), bLong ? FVector(6, 3.4, 11) : FVector(4.5, 2.8, 9) },
		{ bLong ? FVector(12 + Barrel, 0, 4.5) : FVector(8, 0, 3.2), bLong ? FVector(1, 0.5, 5) : FVector(1, 0.5, 2) } };
	for (int32 i = 0; i < ViewParts.Num(); ++i)
	{
		ViewParts[i]->SetVisibility(Character->GetMedical()->IsConscious() && HandsFree());
		ViewParts[i]->SetRelativeTransform(FTransform(Aim * Tilt, Aim.RotateVector(Place + Tilt.RotateVector(Parts[i].At)), Parts[i].Size / 100));
	}
}
