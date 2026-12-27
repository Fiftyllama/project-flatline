#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Session.generated.h"

/** Sends this install's private token when joining, so the server knows a returning player. There are no accounts yet. */
UCLASS()
class FLATLINE_API UFlatlineLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetGameLoginOptions() const override;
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
};
