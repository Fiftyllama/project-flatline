#include "Shots.h"

#include "Camera/CameraComponent.h"
#include "CareComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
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

void Shots::Show(UWorld& World, int32 Weapon, const FVector& Start, const FVector& End, bool bSurface, const AFlatlineCharacter* Victim, bool bOwn)
{
	if (World.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!bOwn)
	{
		const float Pitch = Content::GetMedicalTables()->Weapons[Weapon].Pitch;
		Sounds::PlayAt(&World, Sounds::ECue::Shot, Start, Pitch);
		Sounds::PlayAt(&World, Sounds::ECue::Tail, Start);

		const APlayerController* Player = World.GetFirstPlayerController();
		AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
		if (Me && Me != Victim && FMath::PointDistToSegment(Me->GetEyeLocation(), Start, End) < NearMissCm)
		{
			Me->Suppress();
		}
	}
	if (bSurface)
	{
		Sounds::PlayAt(&World, Sounds::ECue::Surface, End, FMath::FRandRange(0.9f, 1.1f));
		AStaticMeshActor* Mark = World.SpawnActor<AStaticMeshActor>(End, FRotator::ZeroRotator);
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
