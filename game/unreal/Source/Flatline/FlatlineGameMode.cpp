#include "FlatlineGameMode.h"

#include "Brain.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "FlatlineHUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "PackComponent.h"
#include "Theatre.h"

AFlatlineGameMode::AFlatlineGameMode()
{
	DefaultPawnClass = AFlatlineCharacter::StaticClass();
	HUDClass = AFlatlineHUD::StaticClass();
	GameStateClass = AFlatlineGameState::StaticClass();
	PlayerStateClass = AFlatlinePlayerState::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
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
		if (It->ActorHasTag(TEXT("Base")))
		{
			ABaseZone* Zone = GetWorld()->SpawnActorDeferred<ABaseZone>(ABaseZone::StaticClass(), It->GetActorTransform());
			Zone->Side = It->ActorHasTag(TEXT("Side2")) ? 2 : 1;
			Zone->FinishSpawning(It->GetActorTransform());
		}
	}
	SpawnCasualties();
}

void AFlatlineGameMode::SpawnCasualties()
{
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Casualty")))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AFlatlineCharacter* Casualty = GetWorld()->SpawnActor<AFlatlineCharacter>(It->GetActorLocation(), It->GetActorRotation(), Params);
			Casualty->bPatrol = It->ActorHasTag(TEXT("Patrol"));
		}
	}
}

// ---- Sides ----

bool AFlatlineGameMode::IsRoundMap() const
{
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Base")))
		{
			return true;
		}
	}
	return false;
}

AActor* AFlatlineGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	AFlatlinePlayerState* Mine = Player ? Player->GetPlayerState<AFlatlinePlayerState>() : nullptr;
	if (!Mine || !IsRoundMap())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	if (Mine->Side == 0)
	{
		// The smaller side, so numbers stay even.
		int32 Count[3] = {};
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			++Count[AFlatlinePlayerState::SideOf(Other)];
		}
		Mine->Side = Count[2] < Count[1] ? 2 : 1;
		UE_LOG(LogFlatline, Log, TEXT("ROUND player joins side %d"), Mine->Side);
	}
	// The start furthest from anyone already standing there.
	const FName Tag(*FString::Printf(TEXT("Side%d"), Mine->Side));
	APlayerStart* Best = nullptr;
	double BestRoom = -1;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag != Tag)
		{
			continue;
		}
		double Room = TNumericLimits<double>::Max();
		for (TActorIterator<AFlatlineCharacter> Body(GetWorld()); Body; ++Body)
		{
			Room = Body->IsActorBeingDestroyed() ? Room : FMath::Min(Room, FVector::Dist(Body->GetActorLocation(), It->GetActorLocation()));
		}
		if (Room > BestRoom)
		{
			BestRoom = Room;
			Best = *It;
		}
	}
	return Best ? Best : Super::ChoosePlayerStart_Implementation(Player);
}

// ---- Round ----

void AFlatlineGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ABaseZone::Find(*GetWorld(), 1) && ABaseZone::Find(*GetWorld(), 2))
	{
		StepRound(DeltaSeconds);
	}
}

void AFlatlineGameMode::StepRound(float DeltaSeconds)
{
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	const double Now = GetWorld()->GetTimeSeconds();
	int32 Attackers[2] = {}, Defenders[2] = {}, Conscious[2] = {};
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const uint8 Side = It->GetSide();
		if (!Side || !It->GetController() || !It->GetMedical()->IsConscious())
		{
			continue;
		}
		++Conscious[Side - 1];
		for (int32 i = 0; i < 2; ++i)
		{
			if (ABaseZone::Find(*GetWorld(), i + 1)->Contains(It->GetPose().Feet))
			{
				++(Side == i + 1 ? Defenders : Attackers)[i];
			}
		}
	}
	const bool bWasOver = Round.Winner != 0;
	Round.Step(DeltaSeconds, Tables.HoldSeconds, Attackers, Defenders, Conscious);
	if (Round.Winner && !bWasOver)
	{
		RestartAt = Now + Tables.RestartSeconds;
		UE_LOG(LogFlatline, Log, TEXT("ROUND over winner=%d why=%d"), Round.Winner, static_cast<int32>(Round.Why));
	}
	if (Round.Winner && Now >= RestartAt)
	{
		NewRound();
	}

	AFlatlineGameState* Shown = GetGameState<AFlatlineGameState>();
	Shown->bRound = true;
	Shown->bBegan = Round.bBegan;
	Shown->Winner = Round.Winner;
	Shown->Why = Round.Why;
	Shown->RestartIn = Round.Winner ? FMath::Clamp(FMath::CeilToInt(RestartAt - Now), 0, 255) : 0;
	for (int32 i = 0; i < 2; ++i)
	{
		Shown->Held[i] = FMath::Clamp(FMath::FloorToInt(Round.Held[i]), 0, 255);
		Shown->Contested[i] = Round.bContested[i];
	}
}

void AFlatlineGameMode::NewRound()
{
	UE_LOG(LogFlatline, Log, TEXT("ROUND new"));
	Round = FRoundRules();
	TArray<APlayerController*> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		Players.Add(It->Get());
	}
	for (APlayerController* Player : Players)
	{
		if (APawn* Old = Player->GetPawn())
		{
			Player->UnPossess();
			Old->Destroy();
		}
	}
	// Bodies first: a carried brain falls to the ground when its carrier goes.
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<AItemPickup> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ABrainStorage> It(GetWorld()); It; ++It) It->Brains.Reset();
	SpawnCasualties();
	for (APlayerController* Player : Players)
	{
		RestartPlayer(Player);
	}
}
