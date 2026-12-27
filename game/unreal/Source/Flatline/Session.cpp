#include "Session.h"

#include "Engine/World.h"
#include "FlatlineGameMode.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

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
	return TEXT("Token=") + Token.TrimStartAndEnd();
}

void AFlatlineController::BeginPlay()
{
	Super::BeginPlay();
	static bool bTried = false; // once per run: a refused or lost connection lands back on the default map
	FString Address;
	if (!bTried && IsLocalController() && GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("FlatlineJoin="), Address))
	{
		bTried = true;
		ClientTravel(Address, TRAVEL_Absolute);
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
