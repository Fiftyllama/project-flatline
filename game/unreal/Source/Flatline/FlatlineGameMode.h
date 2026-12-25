#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FlatlineGameMode.generated.h"

/** Training range: spawns players, and a casualty at every actor tagged "Casualty" ("Patrol" makes it walk). */
UCLASS()
class FLATLINE_API AFlatlineGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFlatlineGameMode();
	virtual void BeginPlay() override;
};
