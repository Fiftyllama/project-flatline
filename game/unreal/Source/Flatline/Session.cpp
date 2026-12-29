#include "Session.h"

#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineGameMode.h"
#include "FlatlineHUD.h"
#include "FlatlineSettings.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "SocketSubsystem.h"

namespace Flatline::Session
{
	namespace
	{
		FString JoinPassword;
		FString HostPassword;
		int32 HostMaxPlayers = 120;
		FString LastProblem;
		/** Raised by every new join or cancel, so an old name lookup that answers late is ignored. */
		int32 Attempt = 0;
		bool bLookingUp = false;

		void Travel(APlayerController& Player, const FString& Host, int32 Port)
		{
			Player.ClientTravel(FString::Printf(TEXT("%s:%d"), *Host, Port), TRAVEL_Absolute);
		}

		FString Explain(ENetworkFailure::Type Failure, const FString& Detail)
		{
			switch (Failure)
			{
			case ENetworkFailure::ConnectionTimeout: return TEXT("The server does not answer");
			case ENetworkFailure::ConnectionLost: return TEXT("Connection to the server lost");
			case ENetworkFailure::OutdatedClient:
			case ENetworkFailure::OutdatedServer: return TEXT("The server runs a different version of the game");
			case ENetworkFailure::NetDriverListenFailure: return TEXT("Could not host: the port is in use");
			default: return Detail.IsEmpty() ? FString(TEXT("Could not connect")) : Detail;
			}
		}
	}

	bool ParseAddress(const FString& Typed, FString& Host, int32& Port)
	{
		const FString All = Typed.TrimStartAndEnd();
		Port = DefaultPort;
		Host = All;
		FString Number;
		if (All.StartsWith(TEXT("[")))
		{
			int32 End = INDEX_NONE;
			if (!All.FindChar(TEXT(']'), End))
			{
				return false;
			}
			Host = All.Left(End + 1);
			Number = All.Mid(End + 1);
			if (!Number.IsEmpty() && !Number.RemoveFromStart(TEXT(":")))
			{
				return false;
			}
		}
		else if (int32 Colon = INDEX_NONE; All.FindChar(TEXT(':'), Colon))
		{
			Host = All.Left(Colon);
			Number = All.Mid(Colon + 1);
			if (Number.IsEmpty())
			{
				return false;
			}
		}
		if (!Number.IsEmpty())
		{
			Port = Number.IsNumeric() && Number.Len() <= 5 ? FCString::Atoi(*Number) : 0;
		}
		for (const TCHAR Letter : Host)
		{
			if (FChar::IsWhitespace(Letter) || Letter == TEXT('/') || Letter == TEXT('?') || Letter == TEXT('\\'))
			{
				return false;
			}
		}
		return !Host.IsEmpty() && Port > 0 && Port < 65536;
	}

	void Join(APlayerController& Player, const FString& Address, const FString& Password)
	{
		FString Host;
		int32 Port = 0;
		if (!ParseAddress(Address, Host, Port))
		{
			LastProblem = TEXT("That is not an address. Example: 192.168.1.20 or 192.168.1.20:7777");
			return;
		}
		LastProblem.Reset();
		JoinPassword = Password;
		const int32 Mine = ++Attempt;
		ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		if (Host.StartsWith(TEXT("[")) || !Sockets || Sockets->GetAddressFromString(Host))
		{
			Travel(Player, Host, Port);
			return;
		}
		bLookingUp = true;
		Sockets->GetAddressInfoAsync([Mine, Port, Host, Weak = TWeakObjectPtr<APlayerController>(&Player)](FAddressInfoResult Result)
		{
			const FString Found = Result.ReturnCode == SE_NO_ERROR && Result.Results.Num() ? Result.Results[0].Address->ToString(false) : FString();
			AsyncTask(ENamedThreads::GameThread, [Mine, Port, Host, Weak, Found]
			{
				if (Mine != Attempt)
				{
					return;
				}
				bLookingUp = false;
				if (Found.IsEmpty())
				{
					LastProblem = FString::Printf(TEXT("There is no machine called \"%s\""), *Host);
				}
				else if (Weak.IsValid())
				{
					Travel(*Weak, Found, Port);
				}
			});
		}, *Host, nullptr, EAddressInfoFlags::Default, FNetworkProtocolTypes::IPv4);
	}

	void Host(APlayerController& Player, const FString& Map, int32 MaxPlayers, const FString& Password)
	{
		LastProblem.Reset();
		HostPassword = Password;
		HostMaxPlayers = MaxPlayers;
		UGameplayStatics::OpenLevel(&Player, FName(*Map), true, TEXT("listen"));
	}

	void Cancel(UWorld& World)
	{
		++Attempt;
		bLookingUp = false;
		if (GEngine->PendingNetGameFromWorld(&World))
		{
			GEngine->CancelPending(&World);
		}
	}

	void Leave(APlayerController& Player)
	{
		LastProblem.Reset();
		GEngine->HandleDisconnect(Player.GetWorld(), Player.GetWorld()->GetNetDriver());
	}

	bool IsConnecting(UWorld& World)
	{
		return bLookingUp || GEngine->PendingNetGameFromWorld(&World);
	}

	FString& Problem()
	{
		return LastProblem;
	}

	void Watch()
	{
		static bool bWatching = false;
		if (bWatching || !GEngine)
		{
			return;
		}
		bWatching = true;
		GEngine->OnNetworkFailure().AddLambda([](UWorld*, UNetDriver*, ENetworkFailure::Type Failure, const FString& Detail)
		{
			// A refused player also loses the connection; the first message is the reason.
			if (LastProblem.IsEmpty())
			{
				LastProblem = Explain(Failure, Detail);
			}
			UE_LOG(LogFlatline, Log, TEXT("MENU problem: %s"), *LastProblem);
		});
		GEngine->OnTravelFailure().AddLambda([](UWorld*, ETravelFailure::Type, const FString& Detail)
		{
			if (LastProblem.IsEmpty())
			{
				LastProblem = Detail.IsEmpty() ? FString(TEXT("Could not connect")) : Detail;
			}
		});
	}

	FString OwnAddress()
	{
		bool bBindAll = false;
		ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		return Sockets ? Sockets->GetLocalHostAddr(*GLog, bBindAll)->ToString(false) : FString();
	}

	void ReadServerFile()
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("server.ini");
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *File))
		{
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("; Flatline server settings. Restart the server after changing them.\n\n; Players need this to join. Empty: anyone can.\nPassword=\n\nMaxPlayers=%d\n"), HostMaxPlayers), *File);
		}
		for (const FString& Line : Lines)
		{
			FString Key, Value;
			if (Line.StartsWith(TEXT(";")) || !Line.Split(TEXT("="), &Key, &Value))
			{
				continue;
			}
			Key.TrimStartAndEndInline();
			Value.TrimStartAndEndInline();
			if (Key == TEXT("Password"))
			{
				HostPassword = Value;
			}
			else if (Key == TEXT("MaxPlayers") && FCString::Atoi(*Value) > 0)
			{
				HostMaxPlayers = FMath::Min(FCString::Atoi(*Value), 120);
			}
			else
			{
				UE_LOG(LogFlatline, Warning, TEXT("server.ini: \"%s\" ignored"), *Key);
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("FlatlinePassword="), HostPassword);
		UE_LOG(LogFlatline, Log, TEXT("SERVER settings from %s: up to %d players, %s"), *File, HostMaxPlayers, HostPassword.IsEmpty() ? TEXT("no password") : TEXT("password needed"));
	}

	const FString& ServerPassword() { return HostPassword; }
	int32 ServerMaxPlayers() { return HostMaxPlayers; }

	FString Scramble(const FString& Password)
	{
		if (Password.IsEmpty())
		{
			return FString();
		}
		const FTCHARToUTF8 Bytes(*(TEXT("flatline:") + Password));
		FSHAHash Hash;
		FSHA1::HashBuffer(Bytes.Get(), Bytes.Length(), Hash.Hash);
		return Hash.ToString();
	}
}

using namespace Flatline;

FString UFlatlineLocalPlayer::GetGameLoginOptions() const
{
	// Two games on one PC need two: -FlatlineToken=.
	FString Token;
	if (!FParse::Value(FCommandLine::Get(), TEXT("FlatlineToken="), Token))
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("player_token.txt");
		if (!FFileHelper::LoadFileToString(Token, *File) || Token.TrimStartAndEnd().Len() < 16)
		{
			Token = FGuid::NewGuid().ToString();
			FFileHelper::SaveStringToFile(Token, *File);
		}
	}
	const FString Pass = Session::Scramble(Session::JoinPassword);
	return TEXT("Token=") + Token.TrimStartAndEnd() + (Pass.IsEmpty() ? FString() : TEXT("?Pass=") + Pass);
}

FString UFlatlineLocalPlayer::GetNickname() const
{
	const FString& Name = UFlatlineSettings::Get().PlayerName;
	return Name.IsEmpty() ? Super::GetNickname() : Name;
}

void AFlatlineController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController())
	{
		return;
	}
	Session::Watch();
	static bool bTried = false; // once per run: a refused or lost connection lands back in the menu
	if (!bTried)
	{
		bTried = true;
		UFlatlineSettings::WatchOrigin();
		if (const int32 Monitor = UFlatlineSettings::Get().Monitor; Monitor >= 0)
		{
			UFlatlineSettings::MoveToMonitor(Monitor);
		}
		FString Address, Password;
		FParse::Value(FCommandLine::Get(), TEXT("FlatlinePassword="), Password);
		if (GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("FlatlineJoin="), Address))
		{
			Session::Join(*this, Address, Password);
		}
	}
}

void AFlatlineController::PawnLeavingGame()
{
	AFlatlineGameMode* Game = GetWorld()->GetAuthGameMode<AFlatlineGameMode>();
	if (!Game || !Game->LeaveBody(*this))
	{
		Super::PawnLeavingGame();
	}
}

void AFlatlineController::GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const
{
	const AActor* Target = HasAuthority() && !IsLocalController() && GetPawn() ? GetViewTarget() : nullptr;
	if (!Target)
	{
		Super::GetPlayerViewPoint(Location, Rotation);
		return;
	}
	const APawn* Body = Cast<APawn>(Target);
	Location = Body ? Body->GetPawnViewLocation() : Target->GetActorLocation();
	Rotation = GetControlRotation();
}

bool AFlatlineController::InputKey(const FInputKeyEventArgs& Params)
{
	AFlatlineHUD* Menu = Cast<AFlatlineHUD>(GetHUD());
	if (Menu && Params.Event != IE_Released && Menu->FrontKey(Params.Key, Params.Event))
	{
		return true;
	}
	return Super::InputKey(Params);
}

bool UFlatlineViewport::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	AFlatlineHUD* Menu = Player ? Cast<AFlatlineHUD>(Player->GetHUD()) : nullptr;
	return (Menu && Menu->TypeChar(Character)) || Super::InputChar(InViewport, ControllerId, Character);
}

void AMenuGameMode::StartPlay()
{
	// A placed camera keeps to 16:9 by itself. On any other screen the menu would sit between bars, beside where the mouse points.
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
	{
		It->GetCameraComponent()->SetConstraintAspectRatio(false);
	}
	Super::StartPlay();
}

AMenuGameMode::AMenuGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = AFlatlineHUD::StaticClass();
	PlayerControllerClass = AFlatlineController::StaticClass();
}
