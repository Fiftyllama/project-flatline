#include "Shots.h"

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

	TAutoConsoleVariable<int32> CVarLagCompensation(TEXT("flatline.LagCompensation"), 1, TEXT("Rewind targets to what the shooter saw."), ECVF_Cheat);
}

Shots::FShot Shots::Resolve(AActor& Shooter, const Content::FWeaponSpec& Spec, const FVector& Origin, const FVector& Direction, double SeenTime)
{
	UWorld& World = *Shooter.GetWorld();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const FVector End = Origin + Direction * Spec.RangeCm;

	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineShot), false, &Shooter);
	const bool bWall = World.LineTraceSingleByChannel(Wall, Origin, End, ECC_Visibility, Params);
	double Best = bWall ? Wall.Time : 1;

	const double ServerNow = World.GetTimeSeconds();
	const double When = CVarLagCompensation.GetValueOnGameThread() ? FMath::Clamp(SeenTime, ServerNow - MaxRewindSec, ServerNow) : ServerNow;
	AFlatlineCharacter* Victim = nullptr;
	FBodyHit BodyHit;
	for (TActorIterator<AFlatlineCharacter> It(&World); It; ++It)
	{
		if (*It == &Shooter)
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
		const FImpactProfile& Impact = Spec.Impact;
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
	}
	UE_LOG(LogFlatline, Log, TEXT("SHOT shooter=%s victim=%s region=%d organ=%d bone=%d artery=%d rewind_ms=%.0f"), *Shooter.GetName(), Victim ? *Victim->GetName() : TEXT("none"),
		Victim ? static_cast<int32>(BodyHit.Region) : -1, Victim && BodyHit.Organ ? static_cast<int32>(*BodyHit.Organ) : -1, BodyHit.bBone, BodyHit.bArtery, (ServerNow - When) * 1000);
	if (ADevice* Device = Victim ? nullptr : Cast<ADevice>(Wall.GetActor()))
	{
		Device->TakeShot(Spec.Impact.Brute);
	}
	return { FMath::Lerp(Origin, End, Best), bWall && !Victim, Victim };
}

void Shots::Show(UWorld& World, int32 Weapon, const FVector& Start, const FVector& End, bool bSurface, const AFlatlineCharacter* Victim, bool bOwn, const FVector& Muzzle)
{
	if (World.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UFlatlineEffects* Effects = UFlatlineEffects::Get(World);
	const FVector Way = (End - Start).GetSafeNormal();
	const float Kick = Content::GetMedicalTables()->Weapons[Weapon].Kick;
	if (!bOwn)
	{
		Sounds::PlayShot(&World, Weapon, Start);
		if (Effects)
		{
			Effects->Muzzle(Muzzle, Way, FMath::Clamp(Kick, 0.55f, 1.3f));
			if (FMath::FRand() < 0.4f)
			{
				Effects->Tracer(Muzzle, End);
			}
		}

		const APlayerController* Player = World.GetFirstPlayerController();
		AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
		if (Me && Me != Victim && FMath::PointDistToSegment(Me->GetEyeLocation(), Start, End) < NearMissCm)
		{
			Me->Suppress();
		}
	}
	if (Effects && bSurface)
	{
		Effects->Impact(Start, End, FMath::Clamp(Kick, 0.6f, 1.3f));
	}
	if (Effects && Victim)
	{
		Effects->Blood(End, Way);
	}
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
