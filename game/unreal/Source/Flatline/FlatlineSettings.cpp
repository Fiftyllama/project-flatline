#include "FlatlineSettings.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Widgets/SWindow.h"

UFlatlineSettings& UFlatlineSettings::Get()
{
	UFlatlineSettings* Settings = GEngine ? Cast<UFlatlineSettings>(GEngine->GetGameUserSettings()) : nullptr;
	return Settings ? *Settings : *GetMutableDefault<UFlatlineSettings>();
}

void UFlatlineSettings::SetToDefaults()
{
	Super::SetToDefaults();
	MouseSpeed = StickSpeed = Volume = 1;
	FieldOfView = 105;
	bInvertLook = false;
	Monitor = INDEX_NONE;
}

int32 UFlatlineSettings::CountMonitors()
{
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	return Metrics.MonitorInfo.Num();
}

FIntPoint UFlatlineSettings::MonitorSize(int32 Index)
{
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	for (int32 i = 0; i < Metrics.MonitorInfo.Num(); ++i)
	{
		if (i == Index || (Index < 0 && Metrics.MonitorInfo[i].bIsPrimary))
		{
			return FIntPoint(Metrics.MonitorInfo[i].NativeWidth, Metrics.MonitorInfo[i].NativeHeight);
		}
	}
	return FIntPoint(Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight);
}

bool UFlatlineSettings::MoveToMonitor(int32 Index)
{
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	if (!Window || !Metrics.MonitorInfo.IsValidIndex(Index))
	{
		return false;
	}
	// A fullscreen window stays where it is, so it becomes a plain one for the move.
	const EWindowMode::Type Mode = Window->GetWindowMode();
	if (Mode != EWindowMode::Windowed)
	{
		Window->SetWindowMode(EWindowMode::Windowed);
	}
	const FPlatformRect& Area = Metrics.MonitorInfo[Index].WorkArea;
	const FVector2D Size = Window->GetSizeInScreen();
	const FVector2D Room(Area.Right - Area.Left, Area.Bottom - Area.Top);
	Window->MoveWindowTo(FVector2D(Area.Left, Area.Top) + FVector2D(FMath::Max(0.0, (Room.X - Size.X) / 2), FMath::Max(0.0, (Room.Y - Size.Y) / 2)));
	if (Mode != EWindowMode::Windowed)
	{
		Window->SetWindowMode(Mode);
	}
	return true;
}

void UFlatlineSettings::Remember(const FString& Address)
{
	Recent.Remove(Address);
	Recent.Insert(Address, 0);
	Recent.SetNum(FMath::Min(Recent.Num(), 5));
	SaveSettings();
}
