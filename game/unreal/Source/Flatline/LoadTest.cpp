#include "LoadTest.h"

#include "CareComponent.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "FlatlineMovement.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Iris/ReplicationSystem/NetTokenStore.h"
#include "Iris/ReplicationSystem/ReplicationSystem.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "PackComponent.h"
#include "Round.h"
#include "WeaponComponent.h"

DEFINE_LOG_CATEGORY(LogCrowd);

namespace
{
	constexpr double ClientFrame = 1 / 60.0;
	constexpr double MoveInterval = 1 / 45.0; // what the engine's client sends once there are more than ten players
	constexpr double SettleSec = 10, MeasureSec = 20;
}

FLine FLine::Make(FRandomStream& Random)
{
	// Most players are on the same continent, a few are far away or on bad wifi.
	const double Kind = Random.FRand();
	const double Ms = Kind < 0.15 ? Random.FRandRange(15, 30) : Kind < 0.6 ? Random.FRandRange(30, 70) : Kind < 0.85 ? Random.FRandRange(70, 130) : Kind < 0.95 ? Random.FRandRange(130, 200) : Random.FRandRange(200, 300);
	const bool bBad = Random.FRand() < 0.15;
	FLine Line;
	Line.Rtt = Ms / 1000;
	Line.Jitter = (bBad ? Random.FRandRange(20, 60) : Random.FRandRange(1, 8)) / 1000;
	Line.Loss = bBad ? Random.FRandRange(0.01, 0.04) : Random.FRandRange(0, 0.005);
	return Line;
}

// ---- Connection ----

void ULoadConnection::Begin(const FLine& InLine)
{
	Line = InLine;
	// As after a real player's handshake: the control channel is open and the server has heard from them.
	CreateChannelByName(NAME_Control, EChannelCreateFlags::None, 0);
	++InReliable[0];
	InSeq = FNetPacketNotify::SequenceNumberT(static_cast<uint16>(OutPacketId - 1));
	OutSeq = FNetPacketNotify::SequenceNumberT(static_cast<uint16>(InPacketId + 1));
}

void ULoadConnection::LowLevelSend(void* Data, int32 CountBits, FOutPacketTraits& Traits)
{
	const int32 Count = FMath::DivideAndRoundUp(CountBits, 8);
	Bytes += Count + 28; // IP and UDP headers
	++Packets;
	if (Line.Drops())
	{
		return;
	}
	// Only the header is looked at.
	FInFlight& Packet = Down.AddDefaulted_GetRef();
	Packet.At = FMath::Max(FPlatformTime::Seconds() + Line.OneWay(), Down.Num() > 1 ? Down[Down.Num() - 2].At : 0);
	Packet.Data.Append(static_cast<const uint8*>(Data), FMath::Min(Count, 64));
	Packet.Bits = FMath::Min(CountBits, 64 * 8);
}

void ULoadConnection::StepFarEnd(double Now)
{
	if (Now < NextAnswer)
	{
		return;
	}
	NextAnswer = Now + ClientFrame;
	int32 Arrived = 0;
	for (; Arrived < Down.Num() && Down[Arrived].At <= Now; ++Arrived)
	{
		FBitReader Reader(Down[Arrived].Data.GetData(), Down[Arrived].Bits);
		uint32 Header = 0;
		Reader << Header;
		const FNetPacketNotify::SequenceNumberT Seq(static_cast<uint16>(Header >> 18 & 0x3fff));
		for (int32 Ahead = FNetPacketNotify::SequenceNumberT::Diff(Seq, InSeq); Ahead > 0; --Ahead)
		{
			Got.AddDeliveryStatus(Ahead == 1); // those before it were lost
		}
		InSeq = Seq > InSeq ? Seq : InSeq;
	}
	Down.RemoveAt(0, Arrived, EAllowShrinking::No);
	FBitWriter Writer(64 * 8, true);
	constexpr uint32 Words = FNetPacketNotify::SequenceHistoryT::WordCount;
	uint32 Header = static_cast<uint32>(OutSeq.Get()) << 18 | static_cast<uint32>(InSeq.Get()) << 4 | (Words - 1);
	uint16 HistorySeq = InSeq.Get();
	Writer << Header;
	Got.Write(Writer, Words);
	Writer << HistorySeq;
	Writer.WriteBit(1); // packet info follows, as the ping is measured from it
	uint32 Clock = static_cast<uint32>(FMath::Fmod(Now * 1000, 1000.0));
	Writer.SerializeInt(Clock, 1024);
	Writer.WriteBit(0); // no server frame time
	Writer.WriteBit(1); // end of packet
	++OutSeq;
	if (Line.Drops())
	{
		return;
	}
	FInFlight& Packet = Up.AddDefaulted_GetRef();
	Packet.At = FMath::Max(Now + Line.OneWay(), Up.Num() > 1 ? Up[Up.Num() - 2].At : 0);
	Packet.Data.Append(Writer.GetData(), Writer.GetNumBytes());
	Packet.Bits = Writer.GetNumBits();
}

void ULoadConnection::Deliver(double Now)
{
	int32 Arrived = 0;
	for (; Arrived < Up.Num() && Up[Arrived].At <= Now && GetConnectionState() == USOCK_Open; ++Arrived)
	{
		ReceivedRawPacket(Up[Arrived].Data.GetData(), Up[Arrived].Data.Num());
	}
	Up.RemoveAt(0, Arrived, EAllowShrinking::No);
}

// ---- Test ----

bool ULoadTest::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	FString List;
	return IsRunningDedicatedServer() && World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("FlatlineLoad="), List, false) && Super::ShouldCreateSubsystem(Outer);
#endif
}

void ULoadTest::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString List;
	FParse::Value(FCommandLine::Get(), TEXT("FlatlineLoad="), List, false);
	FParse::Value(FCommandLine::Get(), TEXT("LoadReal="), RealPlayers);
	FParse::Value(FCommandLine::Get(), TEXT("LoadHz="), SoldierHz);
	TArray<FString> Parts;
	List.ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		Steps.Add(FCString::Atoi(*Part));
	}
	// The engine's own marks around receiving, the game's tick, and sending.
	Handles[0] = FWorldDelegates::OnWorldTickStart.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float) { if (World == GetWorld()) T0 = FPlatformTime::Seconds(); });
	Handles[1] = FWorldDelegates::OnWorldPreActorTick.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float) { if (World == GetWorld()) T1 = FPlatformTime::Seconds(); });
	Handles[2] = FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float) { if (World == GetWorld()) T2 = FPlatformTime::Seconds(); });
	GetWorld()->OnPostTickFlush().AddWeakLambda(this, [this]
	{
		const double End = FPlatformTime::Seconds();
		if (bMeasuring && T0 > 0)
		{
			Work.Add(End - T0 - Overhead);
			Receive.Add(T1 - T0 + Acks);
			Moving.Add(Moves);
			Game.Add(T2 - T1 - Overhead - Moves - Acks);
			Send.Add(End - T2);
			++Frames;
			for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
			{
				Up += It->GetMedical()->IsConscious();
				Running += It->GetVelocity().SizeSquared2D() > 10000;
			}
			for (const UNetConnection* Connection : GetWorld()->GetNetDriver()->ClientConnections)
			{
				Saturated += Connection->QueuedBits > 0;
				++SaturatedOf;
			}
		}
		Overhead = Moves = Acks = 0;
	});
}

void ULoadTest::Deinitialize()
{
	FWorldDelegates::OnWorldTickStart.Remove(Handles[0]);
	FWorldDelegates::OnWorldPreActorTick.Remove(Handles[1]);
	FWorldDelegates::OnWorldPostActorTick.Remove(Handles[2]);
	Super::Deinitialize();
}

void ULoadTest::AddBot()
{
	UWorld* World = GetWorld();
	UNetDriver* Driver = World->GetNetDriver();
	ULoadConnection* Connection = NewObject<ULoadConnection>(this);
	Connection->InitConnection(Driver, USOCK_Open, World->URL, 0);
	if (UReplicationSystem* Replication = Driver->GetReplicationSystem())
	{
		// InitBase does this for real connections; InitConnection does not.
		const uint32 Id = Connection->GetConnectionHandle().GetParentConnectionId();
		if (Driver->GetNetTokenStore()) Driver->GetNetTokenStore()->InitRemoteNetTokenStoreState(Id);
		Replication->AddConnection(Id);
		Replication->SetConnectionUserData(Id, Connection);
	}
	Connection->InitSendBuffer();
	Connection->Begin(FLine::Make(Random));
	Driver->AddClientConnection(Connection);
	Connection->SetClientWorldPackageName(World->GetOutermost()->GetFName());
	Connection->SetClientLoginState(EClientLoginState::ReceivedJoin);
	Connections.Add(Connection);

	FString Error;
	APlayerController* Player = World->SpawnPlayActor(Connection, ROLE_AutonomousProxy, World->URL, FUniqueNetIdRepl(), Error);
	if (!Player)
	{
		UE_LOG(LogCrowd, Error, TEXT("LOAD could not join: %s"), *Error);
		return;
	}
	if (SoldierHz > 0 && Player->GetPawn())
	{
		Player->GetPawn()->SetNetUpdateFrequency(SoldierHz);
	}
	FBot& Bot = Bots.AddDefaulted_GetRef();
	Bot.Connection = Connection;
	Bot.Player = Player;
	Bot.Line = Connection->Line;
	// Most fight over the middle, some hold the point near their base, a few are at the base.
	const double Side = AFlatlinePlayerState::SideOf(Player->PlayerState) == 1 ? -1 : 1;
	const double Where = Random.FRand();
	Bot.Home = Where < 0.4 ? FVector(Side * 3000, 0, 0) : Where < 0.6 ? FVector(Side * 3000, 11000, 0) : Where < 0.8 ? FVector(Side * 3000, -11000, 0) : Where < 0.9 ? FVector(Side * 26000, Side * -5000, 0) : FVector(Side * 48500, 0, 0);
}

void ULoadTest::Think(FBot& Bot, double Now)
{
	AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(Bot.Player->GetPawn());
	if (!Me)
	{
		return;
	}
	Bot.Player->AcknowledgedPawn = Me;
	const FVector At = Me->GetActorLocation();
	if (Bot.Goal.IsZero() || (Bot.DownSince > 0 && Now > Bot.DownSince + 12))
	{
		// First life, or picked up again after a while on the ground.
		if (Bot.DownSince > 0) Me->ResetSoldier();
		Bot.DownSince = 0;
		Bot.Goal = Bot.Home + FVector(Random.FRandRange(-2500, 2500), Random.FRandRange(-2500, 2500), 0);
		Me->SetActorLocation(Bot.Goal + FVector(0, 0, 95), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	if (!Me->GetMedical()->IsConscious())
	{
		Bot.DownSince = Bot.DownSince > 0 ? Bot.DownSince : Now;
	}
	else
	{
		Bot.DownSince = 0;
	}
	if (Now > Bot.NextGoal || FVector::Dist2D(At, Bot.Goal) < 150)
	{
		Bot.NextGoal = Now + Random.FRandRange(3, 8);
		Bot.Goal = Bot.Home + FVector(Random.FRandRange(-4000, 4000), Random.FRandRange(-4000, 4000), 0);
	}
	if (Now > Bot.NextLook)
	{
		// The nearest enemy in sight.
		Bot.NextLook = Now + Random.FRandRange(0.7, 1.3);
		Bot.Enemy = nullptr;
		double Nearest = 15000;
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			const double Distance = FVector::Dist(It->GetActorLocation(), At);
			if (It->GetSide() != Me->GetSide() && It->GetMedical()->IsConscious() && Distance < Nearest)
			{
				Nearest = Distance;
				Bot.Enemy = *It;
			}
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineLoad), false, Me);
		if (Bot.Enemy.IsValid() && GetWorld()->LineTraceTestByChannel(Me->GetEyeLocation(), Bot.Enemy->GetActorLocation(), ECC_Visibility, Params))
		{
			Bot.Enemy = nullptr;
		}
	}
	if (Now > Bot.NextCare && Me->GetMedical()->IsConscious())
	{
		Bot.NextCare = Now + Random.FRandRange(4, 8);
		const TArray<Flatline::Medical::FWound>& Wounds = Me->GetMedical()->GetPatient()->GetWounds();
		const int32 Open = Wounds.IndexOfByPredicate([](const auto& Wound) { return !Wound.bDressed; });
		if (Open != INDEX_NONE)
		{
			Me->GetCare()->ServerStart(Me, static_cast<uint8>(Flatline::Content::ECareAction::Dress), Open, NAME_None);
		}
	}

	// One move, sent now and arriving after this line's delay.
	Bot.NextMove = FMath::Max(Bot.NextMove + MoveInterval, Now - 0.1);
	Bot.Clock += MoveInterval;
	if (Bot.Line.Drops())
	{
		return;
	}
	FInput Input;
	Input.At = Bot.LastAt = FMath::Max(Now + Bot.Line.OneWay(), Bot.LastAt);
	Input.Stamp = Bot.Clock;
	const FVector Way = (Bot.Goal - At).GetSafeNormal2D();
	Input.Accel = Way * 2300;
	const FVector Aim = Bot.Enemy.IsValid() ? Bot.Enemy->GetActorLocation() - Me->GetEyeLocation() : Way + FVector(0, 0, 0.05 * FMath::Sin(Now));
	Input.Look = Aim.Rotation();
	Input.Flags = !Bot.Enemy.IsValid() ? FSavedMove_Character::FLAG_Custom_2 : 0; // sprints when nobody is in sight
	Input.bFire = Bot.Enemy.IsValid() && Now > Bot.NextShot;
	Input.Seen = GetWorld()->GetGameState()->GetServerWorldTimeSeconds() - Bot.Line.Rtt / 2;
	if (Input.bFire)
	{
		// Bursts of a few seconds with pauses.
		Bot.NextShot = Now + (Random.FRand() < 0.15 ? Random.FRandRange(1, 3) : 0.12);
	}
	Bot.Inputs.Add(Input);
}

void ULoadTest::Apply(FBot& Bot, double Now)
{
	int32 Done = 0;
	AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(Bot.Player->GetPawn());
	for (; Done < Bot.Inputs.Num() && Bot.Inputs[Done].At <= Now; ++Done)
	{
		const FInput& Input = Bot.Inputs[Done];
		if (!Me)
		{
			continue;
		}
		Me->GetFlatlineMovement()->ReceiveTestMove(Input.Stamp, Input.Accel, Input.Look, Input.Flags);
		if (Input.bFire)
		{
			UWeaponComponent* Gun = Me->GetWeapon();
			if (Gun->GetIndex() != 2)
			{
				Me->GetPack()->Equip(TEXT("smg"));
			}
			else if (Gun->GetGun().Rounds == 0 && !Gun->GetGun().bChambered)
			{
				Me->GetPack()->Equip(TEXT("smg")); // endless ammunition
			}
			else
			{
				const FVector Spread = Input.Look.RotateVector(FVector(1, FMath::FRandRange(-0.025, 0.025), FMath::FRandRange(-0.025, 0.025))).GetSafeNormal();
				Gun->ServerFire(2, Me->GetEyeLocation(), Spread, Input.Seen);
				++Shots;
			}
		}
	}
	Bot.Inputs.RemoveAt(0, Done, EAllowShrinking::No);
}

void ULoadTest::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	const AGameStateBase* State = GetWorld()->GetGameState();
	if (!State || !GetWorld()->GetNetDriver() || (Bots.IsEmpty() && State->PlayerArray.Num() < RealPlayers) || Step > Steps.Num())
	{
		return;
	}
	const double Started = FPlatformTime::Seconds();
	for (ULoadConnection* Connection : Connections)
	{
		Connection->StepFarEnd(Now);
	}
	for (FBot& Bot : Bots)
	{
		if (Bot.Player.IsValid() && Now >= Bot.NextMove)
		{
			Think(Bot, Now);
		}
	}
	const double AcksFrom = FPlatformTime::Seconds();
	Overhead += AcksFrom - Started;
	for (ULoadConnection* Connection : Connections)
	{
		Connection->Deliver(Now);
	}
	const double MovesFrom = FPlatformTime::Seconds();
	Acks += MovesFrom - AcksFrom;
	for (FBot& Bot : Bots)
	{
		if (Bot.Player.IsValid())
		{
			Apply(Bot, Now);
		}
	}
	Moves += FPlatformTime::Seconds() - MovesFrom;

	if (Step < Steps.Num() && State->PlayerArray.Num() < Steps[Step])
	{
		AddBot(); // one a frame
		StepAt = Now;
		return;
	}
	if (!bMeasuring && Now > StepAt + SettleSec)
	{
		bMeasuring = true;
		ResetStats(Now);
	}
	if (bMeasuring && Now > MeasureFrom + MeasureSec)
	{
		bMeasuring = false;
		Report(Now);
		StepAt = Now;
		if (++Step == Steps.Num())
		{
			UE_LOG(LogCrowd, Display, TEXT("LOAD done"));
			++Step;
		}
	}
}

void ULoadTest::ResetStats(double Now)
{
	MeasureFrom = Now;
	Medicine = UMedicalComponent::Spent;
	Up = Running = 0;
	Frames = Shots = Saturated = SaturatedOf = 0;
	for (TArray<double>* List : { &Work, &Receive, &Moving, &Game, &Send }) List->Reset();
	for (ULoadConnection* Connection : Connections)
	{
		Connection->Bytes = 0;
		Connection->Packets = 0;
	}
	RealBytes.Reset();
	for (UNetConnection* Connection : GetWorld()->GetNetDriver()->ClientConnections)
	{
		if (!Connection->IsA<ULoadConnection>()) RealBytes.Add(Connection, Connection->OutTotalBytes);
	}
}

void ULoadTest::Report(double Now)
{
	const double Seconds = Now - MeasureFrom;
	auto Mean = [](const TArray<double>& List) { double Sum = 0; for (const double Value : List) Sum += Value; return List.IsEmpty() ? 0 : Sum / List.Num() * 1000; };
	Work.Sort();
	auto At = [&](double Share) { return Work.IsEmpty() ? 0 : Work[FMath::Min(Work.Num() - 1, FMath::FloorToInt(Work.Num() * Share))] * 1000; };
	double Total = 0, Most = 0, LowPing = 1e9, HighPing = 0;
	int32 Closed = 0;
	for (const ULoadConnection* Connection : Connections)
	{
		const double Rate = Connection->Bytes / Seconds / 1000;
		Total += Rate;
		Most = FMath::Max(Most, Rate);
		LowPing = FMath::Min(LowPing, Connection->AvgLag * 1000.0);
		HighPing = FMath::Max(HighPing, Connection->AvgLag * 1000.0);
		Closed += Connection->GetConnectionState() != USOCK_Open;
	}
	double Real = 0;
	for (const auto& Entry : RealBytes)
	{
		if (Entry.Key.IsValid()) Real += (Entry.Key->OutTotalBytes - Entry.Value) / Seconds / 1000;
	}
	UE_LOG(LogCrowd, Display, TEXT("LOAD players=%d real=%d hz=%.1f work=%.1f p95=%.1f max=%.1f receive=%.2f moves=%.2f game=%.2f medicine=%.2f send=%.2f kbs=%.1f kbs_max=%.1f kbs_real=%.1f saturated=%.0f ping=%.0f-%.0f shots=%.0f up=%.0f moving=%.0f closed=%d"),
		GetWorld()->GetGameState()->PlayerArray.Num(), RealBytes.Num(), Frames / Seconds, Mean(Work), At(0.95), At(1), Mean(Receive), Mean(Moving), Mean(Game), (UMedicalComponent::Spent - Medicine) / FMath::Max(Frames, 1) * 1000, Mean(Send),
		Connections.IsEmpty() ? 0 : Total / Connections.Num(), Most, RealBytes.IsEmpty() ? 0 : Real / RealBytes.Num(), SaturatedOf ? 100.0 * Saturated / SaturatedOf : 0, LowPing, HighPing, Shots / Seconds, static_cast<double>(Up) / FMath::Max(Frames, 1), static_cast<double>(Running) / FMath::Max(Frames, 1), Closed);
}
