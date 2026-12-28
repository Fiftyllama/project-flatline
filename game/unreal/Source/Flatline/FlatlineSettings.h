#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "FlatlineSettings.generated.h"

/** The player's own settings, beside the engine's window and quality settings. Saved in GameUserSettings.ini. */
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class FLATLINE_API UFlatlineSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static UFlatlineSettings& Get();
	virtual void SetToDefaults() override;

	/** Moves the game's window to that monitor (counted from 0). False if there is no such monitor or window. */
	static bool MoveToMonitor(int32 Index);
	static int32 CountMonitors();
	/** The size of the monitor in use. */
	static FIntPoint MonitorSize(int32 Index);

	/** Puts an address on top of the list of recent servers. */
	void Remember(const FString& Address);

	UPROPERTY(config) FString PlayerName;
	UPROPERTY(config) float MouseSpeed = 1;
	UPROPERTY(config) float StickSpeed = 1;
	UPROPERTY(config) bool bInvertLook = false;
	UPROPERTY(config) float FieldOfView = 105;
	UPROPERTY(config) float Volume = 1;
	/** INDEX_NONE: wherever the system opens it. */
	UPROPERTY(config) int32 Monitor = INDEX_NONE;
	UPROPERTY(config) TArray<FString> Recent;
};
