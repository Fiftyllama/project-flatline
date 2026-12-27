#include "FlatlineGameMode.h"

#include "Brain.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "FlatlineHUD.h"
#include "Theatre.h"

AFlatlineGameMode::AFlatlineGameMode()
{
	DefaultPawnClass = AFlatlineCharacter::StaticClass();
	HUDClass = AFlatlineHUD::StaticClass();
}

void AFlatlineGameMode::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("OperatingTable")))
		{
			GetWorld()->SpawnActor<AOperatingTable>(It->GetActorLocation(), It->GetActorRotation());
		}
		if (It->ActorHasTag(TEXT("SupplyCabinet")))
		{
			GetWorld()->SpawnActor<ASupplyCabinet>(It->GetActorLocation(), It->GetActorRotation());
		}
		if (It->ActorHasTag(TEXT("BrainStorage")))
		{
			GetWorld()->SpawnActor<ABrainStorage>(It->GetActorLocation(), It->GetActorRotation());
		}
		if (It->ActorHasTag(TEXT("Casualty")))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AFlatlineCharacter* Casualty = GetWorld()->SpawnActor<AFlatlineCharacter>(It->GetActorLocation(), It->GetActorRotation(), Params);
			Casualty->bPatrol = It->ActorHasTag(TEXT("Patrol"));
		}
	}
}
