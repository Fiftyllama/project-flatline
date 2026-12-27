#include "FlatlineGameMode.h"

#include "Brain.h"
#include "Device.h"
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
	auto SideOf = [](const AActor& Point) -> uint8 { return Point.ActorHasTag(TEXT("Side1")) ? 1 : Point.ActorHasTag(TEXT("Side2")) ? 2 : 0; };
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("OperatingTable")))
		{
			GetWorld()->SpawnActor<AOperatingTable>(It->GetActorLocation(), It->GetActorRotation());
		}
		if (It->ActorHasTag(TEXT("SupplyCabinet")))
		{
			GetWorld()->SpawnActor<ASupplyCabinet>(It->GetActorLocation(), It->GetActorRotation())->Side = SideOf(**It);
		}
		if (It->ActorHasTag(TEXT("OrganPrinter")) || It->ActorHasTag(TEXT("BodyMachine")))
		{
			AMachine* Machine = GetWorld()->SpawnActorDeferred<AMachine>(AMachine::StaticClass(), It->GetActorTransform());
			Machine->Kind = It->ActorHasTag(TEXT("OrganPrinter")) ? EMachine::Printer : EMachine::Bodies;
			Machine->Side = SideOf(**It);
			Machine->FinishSpawning(It->GetActorTransform());
		}
		if (It->ActorHasTag(TEXT("BrainStorage")))
		{
			GetWorld()->SpawnActor<ABrainStorage>(It->GetActorLocation(), It->GetActorRotation());
		}
		if (It->ActorHasTag(TEXT("ResourcePoint")))
		{
			AResourcePoint* Point = GetWorld()->SpawnActorDeferred<AResourcePoint>(AResourcePoint::StaticClass(), It->GetActorTransform());
			Point->Label = It->Tags.Num() > 1 ? It->Tags[1].ToString() : FString(TEXT("?"));
			Point->FinishSpawning(It->GetActorTransform());
		}
		if (It->ActorHasTag(TEXT("Base")))
		{
			ABaseZone* Zone = GetWorld()->SpawnActorDeferred<ABaseZone>(ABaseZone::StaticClass(), It->GetActorTransform());
			Zone->Side = It->ActorHasTag(TEXT("Side2")) ? 2 : 1;
			Zone->FinishSpawning(It->GetActorTransform());
		}
	}
	Pool[0] = Pool[1] = Flatline::Content::GetMedicalTables()->StartPoints;
	SpawnCasualties();
	SpawnDefences();
}

void AFlatlineGameMode::SpawnDefences()
{
	for (TActorIterator<ADevice> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ABaseZone> It(GetWorld()); It; ++It)
	{
		// Beside the gate, over the front wall; and behind the zone, above everything.
		const FRotator Facing(0, It->Side == 2 ? 180 : 0, 0);
		const FVector Centre = It->GetActorLocation() * FVector(1, 1, 0);
		FPackItem Turret = FPackItem::Make(TEXT("turret"));
		Turret.bMag = true;
		Turret.Rounds = Flatline::Content::GetMedicalTables()->Weapons[Flatline::Content::GetMedicalTables()->Devices.FindChecked(Turret.Item).Weapon].Magazine;
		ADevice::Place(*GetWorld(), Turret, It->Side, Centre + Facing.RotateVector(FVector(700, 550, 0)), Facing.Yaw, true);
		ADevice::Place(*GetWorld(), FPackItem::Make(TEXT("camera")), It->Side, Centre + Facing.RotateVector(FVector(-500, -900, 0)), Facing.Yaw, true);
	}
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
		JoinSquad(*Mine);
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

bool AFlatlineGameMode::Spend(uint8 Side, int32 Price)
{
	if ((Side != 1 && Side != 2) || Pool[Side - 1] < Price)
	{
		return false;
	}
	Pool[Side - 1] -= Price;
	return true;
}

// ---- Squads and role slots ----

void AFlatlineGameMode::JoinSquad(AFlatlinePlayerState& Player) const
{
	// The first squad with room.
	TMap<uint8, int32> Members;
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AFlatlinePlayerState* Mate = Cast<AFlatlinePlayerState>(Other);
		if (Mate && Mate != &Player && Mate->Side == Player.Side)
		{
			++Members.FindOrAdd(Mate->Squad);
		}
	}
	Player.Squad = 1;
	while (Members.FindRef(Player.Squad) >= Flatline::Content::GetMedicalTables()->SquadSize)
	{
		++Player.Squad;
	}
}

bool AFlatlineGameMode::HasRoleSlot(const AFlatlinePlayerState& Player, int32 Wanted) const
{
	const TArray<Flatline::Content::FRoleSpec>& Roles = Flatline::Content::GetMedicalTables()->Roles;
	if (!Roles.IsValidIndex(Wanted) || Player.Side == 0)
	{
		return Roles.IsValidIndex(Wanted);
	}
	int32 SideSize = 0, InSide = 0, InSquad = 0;
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AFlatlinePlayerState* Mate = Cast<AFlatlinePlayerState>(Other);
		if (!Mate || Mate->Side != Player.Side)
		{
			continue;
		}
		++SideSize;
		if (Mate != &Player && Mate->bJobChosen && Mate->Job == Wanted)
		{
			++InSide;
			InSquad += Mate->Squad == Player.Squad;
		}
	}
	return Roles[Wanted].HasRoom(InSide, InSquad, SideSize);
}

void AFlatlineGameMode::StepRoles()
{
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	const double Now = GetWorld()->GetTimeSeconds();
	bool bReal[2] = {}, bInterim[2] = {};
	TArray<TPair<AFlatlinePlayerState*, bool>> Players; // and whether they are up and active
	for (APlayerState* State : GameState->PlayerArray)
	{
		AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(State);
		if (!Player || Player->Side == 0)
		{
			continue;
		}
		const AFlatlineCharacter* Body = Cast<AFlatlineCharacter>(Player->GetPawn());
		const bool bUp = Body && Body->GetMedical()->IsConscious();
		const FRotator Look = Body && Body->GetController() ? Body->GetController()->GetControlRotation() : FRotator::ZeroRotator;
		// The idle clock starts on waking, not while they could do nothing.
		if (!bUp || Player->LastActive == 0 || !Look.Equals(Player->LastLook, 0.1) || Body->GetVelocity().SizeSquared2D() > 100)
		{
			Player->LastActive = Now;
		}
		Player->LastLook = Look;
		const bool bAble = bUp && Now - Player->LastActive < Tables.IdleSeconds;
		bReal[Player->Side - 1] |= bAble && Player->bJobChosen && Tables.Roles[Player->Job].bSpends;
		Players.Emplace(Player, bAble);
	}
	for (const auto& [Player, bAble] : Players)
	{
		if (Player->bActing && (bReal[Player->Side - 1] || !bAble))
		{
			Player->bActing = false;
			UE_LOG(LogFlatline, Log, TEXT("ROUND side %d interim quartermaster ends"), Player->Side);
		}
		bInterim[Player->Side - 1] |= Player->bActing;
	}
	for (const auto& [Player, bAble] : Players)
	{
		Player->bCanStandIn = bAble && !bReal[Player->Side - 1] && !bInterim[Player->Side - 1];
		uint8 Open = 0;
		for (int32 i = 0; i < Tables.Roles.Num(); ++i)
		{
			Open |= HasRoleSlot(*Player, i) ? 1 << i : 0;
		}
		Player->RolesOpen = Open;
	}
}

void AFlatlineGameMode::StandIn(AFlatlinePlayerState& Player)
{
	StepRoles();
	if (Player.bCanStandIn)
	{
		Player.bActing = true;
		StepRoles();
		UE_LOG(LogFlatline, Log, TEXT("ROUND side %d has an interim quartermaster"), Player.Side);
	}
}

void AFlatlineGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ABaseZone::Find(*GetWorld(), 1) && ABaseZone::Find(*GetWorld(), 2))
	{
		StepRound(DeltaSeconds);
		if (GetWorld()->GetTimeSeconds() >= NextRoles)
		{
			NextRoles = GetWorld()->GetTimeSeconds() + 0.25;
			StepRoles();
		}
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

	double Income[2] = { Tables.BaseIncomePerMin, Tables.BaseIncomePerMin };
	for (TActorIterator<AResourcePoint> Point(GetWorld()); Point; ++Point)
	{
		int32 Present[2] = {};
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			if (It->GetSide() && It->GetController() && It->GetMedical()->IsConscious() && Point->Contains(It->GetPose().Feet))
			{
				++Present[It->GetSide() - 1];
			}
		}
		if (Round.bBegan && !Round.Winner)
		{
			Point->Step(DeltaSeconds, Present);
		}
		if (Point->Side)
		{
			Income[Point->Side - 1] += Tables.PointIncomePerMin;
		}
	}
	for (int32 i = 0; i < 2; ++i)
	{
		Pool[i] += Round.bBegan && !Round.Winner ? Income[i] * DeltaSeconds / 60 : 0;
	}
	for (APlayerState* Player : GameState->PlayerArray)
	{
		if (AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Player); Mine && Mine->Side)
		{
			Mine->Pool = FMath::Clamp(FMath::FloorToInt(Pool[Mine->Side - 1]), 0, 65535);
			Mine->IncomePerMin = FMath::RoundToInt(Income[Mine->Side - 1]);
		}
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
	Pool[0] = Pool[1] = Flatline::Content::GetMedicalTables()->StartPoints;
	for (TActorIterator<AResourcePoint> It(GetWorld()); It; ++It) It->Reset();
	for (TActorIterator<AMachine> It(GetWorld()); It; ++It) It->Reset();
	for (APlayerState* Player : GameState->PlayerArray)
	{
		if (AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Player))
		{
			Mine->Job = 0;
			Mine->bJobChosen = false;
			Mine->bActing = false;
		}
	}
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
	SpawnDefences();
	for (APlayerController* Player : Players)
	{
		RestartPlayer(Player);
	}
}
