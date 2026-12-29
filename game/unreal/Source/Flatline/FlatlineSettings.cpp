#include "FlatlineSettings.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Flatline.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Containers/Ticker.h"
#include "Widgets/SWindow.h"

#if FLATLINE_SDL
#include "SDL3/SDL.h"
#endif

namespace
{
	int32 PrimaryMonitor(const FDisplayMetrics& Metrics)
	{
		return FMath::Max(0, Metrics.MonitorInfo.IndexOfByPredicate([](const FMonitorInfo& Info) { return Info.bIsPrimary; }));
	}

	/** Under Wayland a program cannot place its window, only say which monitor to fill, and the engine always asks for the one at 0,0. True if this is Wayland. */
	bool FillMonitor(const TSharedPtr<SWindow>& Window, const FMonitorInfo& Monitor)
	{
#if FLATLINE_SDL
		const char* Driver = SDL_GetCurrentVideoDriver();
		if (Driver && !FCStringAnsi::Strcmp(Driver, "wayland"))
		{
			const TSharedPtr<FGenericWindow> Native = Window ? Window->GetNativeWindow() : nullptr;
			if (Native && Window->GetWindowMode() != EWindowMode::Windowed)
			{
				SDL_Window* Handle = static_cast<SDL_Window*>(Native->GetOSWindowHandle());
				SDL_SetWindowPosition(Handle, Monitor.DisplayRect.Left, Monitor.DisplayRect.Top);
				SDL_SyncWindow(Handle);
			}
			return true;
		}
#endif
		return false;
	}
}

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
	bInvertLook = bShowRate = false;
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
	if (FillMonitor(Window, Metrics.MonitorInfo[Index]))
	{
		return true;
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

void UFlatlineSettings::WatchOrigin()
{
#if FLATLINE_SDL
	// Under Wayland the engine believes its window is at 0,0, but counts the mouse from the corner of the whole desktop. On a monitor that does not
	// start at 0,0 every click then lands beside the pointer, by as much as the monitors before it are wide.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
	{
		const char* Driver = SDL_GetCurrentVideoDriver();
		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		const TSharedPtr<FGenericWindow> Native = Window ? Window->GetNativeWindow() : nullptr;
		if (!Driver || FCStringAnsi::Strcmp(Driver, "wayland") || !Native)
		{
			return true;
		}
		int32 X = 0, Y = 0;
		const FVector2D Known = Window->GetPositionInScreen();
		if (SDL_GetWindowPosition(static_cast<SDL_Window*>(Native->GetOSWindowHandle()), &X, &Y) && !Known.Equals(FVector2D(X, Y), 0.5))
		{
			UE_LOG(LogFlatline, Log, TEXT("WINDOW at %d,%d, the engine had %.0f,%.0f"), X, Y, Known.X, Known.Y);
			FSlateApplication::Get().OnMovedWindow(Native.ToSharedRef(), X, Y);
		}
		return true;
	}), 0.2f);
#endif
}

void UFlatlineSettings::SetGraphics(int32 Level)
{
	float Normal = 0, Scale = 0, Low = 0, High = 0;
	GetResolutionScaleInformationEx(Normal, Scale, Low, High);
	SetOverallScalabilityLevel(FMath::Clamp(Level, 0, 3));
	SetResolutionScaleValueEx(Scale); // a level would change it too
}

void UFlatlineSettings::ApplySoon(bool bWindow)
{
	bWindowToo |= bWindow;
	if (!bApplying)
	{
		bApplying = true;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float) { ApplyNow(); return false; }));
	}
}

void UFlatlineSettings::ApplyNow()
{
	bApplying = false;
	if (bWindowToo)
	{
		bWindowToo = false;
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		const int32 Index = Metrics.MonitorInfo.IsValidIndex(Monitor) ? Monitor : PrimaryMonitor(Metrics);
		const bool bKnown = Metrics.MonitorInfo.IsValidIndex(Index);
		if (bKnown && Monitor >= 0)
		{
			SetDisplayProperties(Metrics.MonitorInfo[Index].ID, Index);
			MoveToMonitor(Index);
		}
		ApplyResolutionSettings(false);
		ConfirmVideoMode();
		if (bKnown)
		{
			FillMonitor(GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr, Metrics.MonitorInfo[Index]); // the engine may just have sent it elsewhere
		}
	}
	ApplyNonResolutionSettings();
	SaveSettings();
}

void UFlatlineSettings::Remember(const FString& Address)
{
	Recent.Remove(Address);
	Recent.Insert(Address, 0);
	Recent.SetNum(FMath::Min(Recent.Num(), 5));
	SaveSettings();
}
