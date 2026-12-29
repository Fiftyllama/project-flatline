#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Session.generated.h"

/** Joining, hosting and leaving. */
namespace Flatline::Session
{
	constexpr int32 DefaultPort = 7777;

	/** Splits "host", "host:port" or "[v6]:port". False if it cannot be an address. */
	FLATLINE_API bool ParseAddress(const FString& Typed, FString& Host, int32& Port);
	/** Looks the name up first: the engine takes "name:port" without a dot for something else and loads its default map. */
	void Join(APlayerController& Player, const FString& Address, const FString& Password);
	void Host(APlayerController& Player, const FString& Map, int32 MaxPlayers, const FString& Password);
	/** Back to the main menu, from anywhere. */
	void Leave(APlayerController& Player);
	/** Stops a join that is still under way. */
	void Cancel(UWorld& World);
	bool IsConnecting(UWorld& World);
	/** Why the last connection failed or ended, for the menu. */
	FString& Problem();
	/** Listens for failed connections. Once per run. */
	void Watch();

	/** This machine's address on the home network. */
	FString OwnAddress();

	/** The host's side: what Saved/server.ini or the host page asks for. */
	void ReadServerFile();
	const FString& ServerPassword();
	int32 ServerMaxPlayers();
	/** Sent instead of the password itself, which would end up in the server's log. Empty for no password. */
	FLATLINE_API FString Scramble(const FString& Password);
}

/** Sends this install's private token when joining, so the server knows a returning player. There are no accounts yet. */
UCLASS()
class FLATLINE_API UFlatlineLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetGameLoginOptions() const override;
	virtual FString GetNickname() const override;
};

UCLASS()
class FLATLINE_API AFlatlineController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Joins the server named with -FlatlineJoin=address[:port]. A Shipping client ignores the plain address the engine normally accepts. */
	virtual void BeginPlay() override;

	/** In a round the body stays behind instead of vanishing. */
	virtual void PawnLeavingGame() override;

	/**
	 * What is near enough to be sent is judged from here. The engine asks the player's machine for its camera, but that only reports while the
	 * player walks: anyone placed somewhere and standing still was not sent what lay around them. The server knows where they are.
	 */
	virtual void GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const override;

	/** The front menu takes every key while it is open; Esc or Start opens it. */
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
};

/** Passes typed characters to the menu, so any keyboard layout works. */
UCLASS()
class FLATLINE_API UFlatlineViewport : public UGameViewportClient
{
	GENERATED_BODY()

public:
	virtual bool InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character) override;
};

/** The main menu's map: no soldier, no round. */
UCLASS()
class FLATLINE_API AMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMenuGameMode();
	virtual void RestartPlayer(AController* NewPlayer) override {}
	virtual void StartPlay() override;
};
