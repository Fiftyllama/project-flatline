#include "Shots.h"

#include "Ballistics.h"
#include "Camera/CameraComponent.h"
#include "CareComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Effects.h"
#include "EngineUtils.h"
#include "Device.h"
#include "Flatline.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr double MaxRewindSec = 0.35;
	constexpr double NearMissCm = 150;
	constexpr double BodyNearCm = 300; // no closer look at anyone further off

	TAutoConsoleVariable<int32> CVarLagCompensation(TEXT("flatline.LagCompensation"), 1, TEXT("Rewind targets to what the shooter saw."), ECVF_Cheat);

	void Hurt(AFlatlineCharacter& Victim, const FBodyHit& BodyHit, const FImpactProfile& Impact, const FVector& At, const FVector& Direction)
	{
		FHit Hit;
		Hit.Region = BodyHit.Region;
		Hit.Damage = Impact.Brute;
		Hit.Organ = BodyHit.Organ;
		Hit.bBone = BodyHit.bBone;
		Hit.bArtery = BodyHit.bArtery;
		Hit.Profile = Impact;
		const bool bFromBehind = FVector::DotProduct(Direction, Victim.GetActorForwardVector()) > 0;
		Victim.GetMedical()->TakeHit(Hit, bFromBehind);
		Victim.ClientStruck();
		Victim.MulticastBlood(At, Direction);
	}
}

// ---- Firing ----

void Shots::Fire(AActor& Shooter, int32 Weapon, const FVector& Origin, const FVector& Direction, double SeenTime, TFunction<void()> OnHit)
{
	const double Now = Shooter.GetWorld()->GetTimeSeconds();
	UBullets::FBullet Bullet;
	Bullet.Shooter = &Shooter;
	Bullet.Weapon = Weapon;
	Bullet.Origin = Origin;
	Bullet.Rewind = CVarLagCompensation.GetValueOnGameThread() ? FMath::Clamp(Now - SeenTime, 0.0, MaxRewindSec) : 0;
	Bullet.OnHit = MoveTemp(OnHit);
	Bullet.bReal = true;
	Shooter.GetWorld()->GetSubsystem<UBullets>()->Add(MoveTemp(Bullet), Direction);
}

void Shots::Show(AActor& Shooter, int32 Weapon, const FVector& Origin, const FVector& Direction, const FVector& Muzzle, bool bOwn)
{
	if (Shooter.GetNetMode() != NM_DedicatedServer)
	{
		UBullets::FBullet Bullet;
		Bullet.Shooter = &Shooter;
		Bullet.Weapon = Weapon;
		Bullet.Origin = Origin;
		Bullet.bOwn = bOwn;
		Bullet.Aside = Muzzle - Origin;
		Shooter.GetWorld()->GetSubsystem<UBullets>()->Add(MoveTemp(Bullet), Direction);
	}
}

void Shots::Hear(UWorld& World, int32 Weapon, const FVector& Origin, const FVector& Direction, const FVector& Muzzle)
{
	Sounds::PlayShot(&World, Weapon, Origin);
	if (UFlatlineEffects* Effects = UFlatlineEffects::Get(World))
	{
		Effects->Muzzle(Muzzle, Direction, FMath::Clamp(Content::GetMedicalTables()->Weapons[Weapon].Kick, 0.55, 1.3));
	}
}

// ---- Flying ----

void UBullets::Add(FBullet&& Bullet, const FVector& Direction)
{
	const Content::FWeaponSpec& Gun = Content::GetMedicalTables()->Weapons[Bullet.Weapon];
	Bullet.Velocity = Direction * Gun.SpeedCm;
	Bullet.Life = Gun.RangeCm / Gun.SpeedCm;
	Bullet.Fired = GetWorld()->GetTimeSeconds();
	Bullet.Id = Bullet.bReal ? ++RealCount : Bullet.bOwn ? ++OwnCount : 0;
	UFlatlineEffects* Effects = UFlatlineEffects::Get(*GetWorld());
	if (!Bullet.bReal && Effects && Gun.TracerEvery > 0 && Shown.FindOrAdd(Bullet.Shooter)++ % Gun.TracerEvery == 0)
	{
		Bullet.Streak = Effects->TakeStreak();
	}
	Bullets.Add(MoveTemp(Bullet));
}

void UBullets::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = Bullets.Num() - 1; i >= 0; --i)
	{
		if (!Fly(Bullets[i], Now))
		{
			if (UStaticMeshComponent* Streak = Bullets[i].Streak.Get())
			{
				UFlatlineEffects::Get(*GetWorld())->DropStreak(*Streak);
			}
			Bullets.RemoveAtSwap(i, EAllowShrinking::No);
		}
	}
}

bool UBullets::Fly(FBullet& Bullet, double Now)
{
	UWorld& World = *GetWorld();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const double Until = FMath::Min(Now - Bullet.Fired, Bullet.Life);
	if (Until <= Bullet.Age)
	{
		return Bullet.Age < Bullet.Life;
	}
	const FVector From = Ballistics::At(Bullet.Origin, Bullet.Velocity, Bullet.Age);
	const FVector To = Ballistics::At(Bullet.Origin, Bullet.Velocity, Until);
	const FVector Way = (To - From).GetSafeNormal();

	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineShot), false, Bullet.Shooter.Get());
	const bool bWall = World.LineTraceSingleByChannel(Wall, From, To, ECC_Visibility, Params);
	double Best = bWall ? Wall.Time : 1;
	AFlatlineCharacter* Victim = nullptr;
	FBodyHit BodyHit;
	for (TActorIterator<AFlatlineCharacter> It(&World); It; ++It)
	{
		if (*It == Bullet.Shooter)
		{
			continue;
		}
		// Where they were as the bullet went by: this machine's own picture, or what the shooter's screen showed at that moment.
		// Never their present place: they may have been moved since.
		auto PoseWhen = [&](double Share) { return Bullet.bReal ? It->GetPoseAt(Bullet.Fired + FMath::Lerp(Bullet.Age, Until, Share) - Bullet.Rewind) : It->GetPose(); };
		FBodyPose Pose = PoseWhen(0.5);
		const FVector Middle = Pose.Feet + FVector(0, 0, 90);
		if (FMath::PointDistToSegmentSquared(Middle, From, To) > FMath::Square(BodyNearCm))
		{
			continue;
		}
		const double Share = FMath::Clamp(FVector::DotProduct(Middle - From, To - From) / FVector::DistSquared(From, To), 0.0, 1.0);
		Pose = PoseWhen(Share);
		if (const double Gap = FMath::PointDistToSegment(Pose.Feet + FVector(0, 0, 100), From, To); Gap < Bullet.NearestCm)
		{
			Bullet.NearestCm = Gap;
			Bullet.Nearest = Pose.Feet;
			Bullet.NearestStride = Pose.Stride;
			Bullet.NearestSpeed = It->GetVelocity().Y;
			Bullet.NearestAge = FMath::Lerp(Bullet.Age, Until, Share);
		}
		const TOptional<FBodyHit> Hit = TraceBody(Tables.Anatomy, Pose, From, To, It->GetMedical()->GetVisible().Missing);
		if (Hit && Hit->Time < Best)
		{
			Best = Hit->Time;
			BodyHit = *Hit;
			Victim = *It;
		}
	}
	const FVector End = FMath::Lerp(From, To, Best);
	const double Flown = FMath::Lerp(Bullet.Age, Until, Best);
	const bool bSpent = Victim || bWall || Until >= Bullet.Life;
	Bullet.Age = Until;

	if (Bullet.bReal)
	{
		const FImpactProfile& Impact = Tables.Weapons[Bullet.Weapon].Impact;
		if (Victim)
		{
			Hurt(*Victim, BodyHit, Impact, End, Way);
			if (Bullet.OnHit)
			{
				Bullet.OnHit();
			}
		}
		else if (ADevice* Device = Cast<ADevice>(Wall.GetActor()))
		{
			Device->TakeShot(Impact.Brute);
		}
		if (bSpent)
		{
			UE_LOG(LogFlatline, Log, TEXT("SHOT shooter=%s victim=%s region=%d organ=%d bone=%d artery=%d rewind_ms=%.0f flight_ms=%.0f id=%d hit=%d body=%.0f,%.0f gap=%.0f at_ms=%.0f stride=%.2f vy=%.0f"), *GetNameSafe(Bullet.Shooter.Get()), Victim ? *Victim->GetName() : TEXT("none"),
				Victim ? static_cast<int32>(BodyHit.Region) : -1, Victim && BodyHit.Organ ? static_cast<int32>(*BodyHit.Organ) : -1, BodyHit.bBone, BodyHit.bArtery, Bullet.Rewind * 1000, Flown * 1000, Bullet.Id, Victim != nullptr, Bullet.Nearest.X, Bullet.Nearest.Y, Bullet.NearestCm, Bullet.NearestAge * 1000, Bullet.NearestStride, Bullet.NearestSpeed);
		}
		return !bSpent;
	}

	if (!Bullet.bOwn && !Bullet.bPassed)
	{
		const APlayerController* Player = World.GetFirstPlayerController();
		AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
		if (Me && Me != Victim && Me != Bullet.Shooter && FMath::PointDistToSegment(Me->GetEyeLocation(), From, End) < NearMissCm)
		{
			Bullet.bPassed = true;
			Me->Suppress();
		}
	}
	UFlatlineEffects* Effects = UFlatlineEffects::Get(World);
	if (Effects && bWall && !Victim)
	{
		Effects->Impact(From, End, FMath::Clamp(Tables.Weapons[Bullet.Weapon].Kick, 0.6, 1.3));
	}
	if (UStaticMeshComponent* Streak = Bullet.Streak.Get())
	{
		// As long as the bullet travels in about a hundredth of a second, and never reaching back behind the muzzle.
		const double Covered = Bullet.Velocity.Size() * Flown;
		const double Length = FMath::Min(Bullet.Velocity.Size() * 0.011, Covered);
		const FVector Aside = Bullet.Aside * FMath::Max(0.0, 1 - Covered / 4000);
		const FVector Middle = End + Aside - Way * Length / 2;
		// Its glow carries: never thinner than a few pixels, however far off.
		const APlayerController* Viewer = World.GetFirstPlayerController();
		const double Away = Viewer && Viewer->PlayerCameraManager ? FVector::Dist(Viewer->PlayerCameraManager->GetCameraLocation(), Middle) : 0;
		const double Thick = FMath::Max(1.7, Away * 0.0035);
		Streak->SetWorldTransform(FTransform(Way.Rotation(), Middle, FVector(Length / 3.2, Thick, Thick)));
		Streak->SetVisibility(Length > 50);
		UE_LOG(LogFlatline, Verbose, TEXT("STREAK at %s length %.0f thick %.1f"), *Middle.ToCompactString(), Length, Thick);
	}
	if (bSpent && Bullet.bOwn)
	{
		UE_LOG(LogFlatline, Log, TEXT("SEEN id=%d hit=%d body=%.0f,%.0f gap=%.0f at_ms=%.0f region=%d stride=%.2f vy=%.0f"), Bullet.Id, Victim != nullptr, Bullet.Nearest.X, Bullet.Nearest.Y, Bullet.NearestCm, Bullet.NearestAge * 1000, Victim ? static_cast<int32>(BodyHit.Region) : -1, Bullet.NearestStride, Bullet.NearestSpeed);
	}
	return !bSpent; // a body stops it here; whether that counted is for the server to say
}

double Shots::SeenTime(const UWorld& World, const AActor* Self, const FVector& Origin, const FVector& Direction)
{
	// Each body on screen is shown at its own moment, so use the one closest to the line of fire.
	const AFlatlineCharacter* Target = nullptr;
	double Best = 0.9;
	for (TActorIterator<AFlatlineCharacter> It(&World); It; ++It)
	{
		const double Alignment = FVector::DotProduct(Direction, (It->GetActorLocation() - Origin).GetSafeNormal());
		if (*It != Self && Alignment > Best)
		{
			Best = Alignment;
			Target = *It;
		}
	}
	const AGameStateBase* GameState = World.GetGameState();
	return Target ? Target->GetShownServerTime() : GameState ? GameState->GetServerWorldTimeSeconds() : 0;
}
