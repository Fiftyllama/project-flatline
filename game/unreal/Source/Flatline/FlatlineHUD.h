#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "FlatlineHUD.generated.h"

/** Greybox overlay: aim point, ammunition, and a development readout on F3. */
UCLASS()
class FLATLINE_API AFlatlineHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
