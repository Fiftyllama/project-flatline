// The front menu: main page, joining, hosting, settings, and the pause page during a game.

#include "FlatlineHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "FlatlineSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Session.h"

using namespace Flatline;

namespace
{
	const FLinearColor Pale(0.86f, 0.84f, 0.76f);
	const FLinearColor Teal(0.25f, 0.8f, 0.65f);
	const FLinearColor Amber(0.95f, 0.65f, 0.25f);
	const FLinearColor Dark(0.045f, 0.075f, 0.09f);
	const TCHAR* Maps[][2] = { { TEXT("Round: Front"), TEXT("/Game/Maps/Front") }, { TEXT("Training range"), TEXT("/Game/Maps/Range") } };
	const int32 Sizes[] = { 2, 8, 16, 20, 32, 40, 60, 80, 100, 120 };
	const FIntPoint WindowSizes[] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3200, 1800 }, { 3840, 2160 } };
	const float Limits[] = { 30, 40, 60, 90, 120, 144, 240, 0 };

	template <typename T>
	T Step(TConstArrayView<T> All, T Now, int32 Way)
	{
		int32 At = All.IndexOfByKey(Now);
		if (At == INDEX_NONE)
		{
			At = Way > 0 ? -1 : All.Num();
		}
		return All[FMath::Clamp(At + Way, 0, All.Num() - 1)];
	}
}

bool AFlatlineHUD::IsFrontOpen() const
{
	return Page >= EPage::Main;
}

bool AFlatlineHUD::IsMenuWorld() const
{
	const AGameModeBase* Mode = GetWorld()->GetAuthGameMode();
	return Mode && Mode->IsA<AMenuGameMode>();
}

void AFlatlineHUD::OpenFront(EPage NewPage)
{
	Editing = EField::None;
	OpenPage(NewPage);
	if (NewPage == EPage::Settings)
	{
		FieldText(EField::Name) = UFlatlineSettings::Get().PlayerName;
	}
}

FString& AFlatlineHUD::FieldText(EField Field)
{
	static FString Texts[4]; // kept from one map to the next
	return Texts[static_cast<int32>(Field)];
}

void AFlatlineHUD::FrontBack()
{
	if (Editing != EField::None)
	{
		Editing = EField::None;
	}
	else if (Session::IsConnecting(*GetWorld()))
	{
		Session::Cancel(*GetWorld());
	}
	else if (Page == EPage::Pause)
	{
		OpenFront(EPage::None);
	}
	else if (Page != EPage::Main)
	{
		OpenFront(IsMenuWorld() ? EPage::Main : EPage::Pause);
	}
}

bool AFlatlineHUD::FrontKey(const FKey& Key, EInputEvent Event)
{
	const bool bStart = Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right;
	if (!IsFrontOpen())
	{
		if (!bStart || Event != IE_Pressed)
		{
			return false;
		}
		if (IsMenuOpen())
		{
			Close();
		}
		else
		{
			OpenFront(EPage::Pause);
		}
		return true;
	}
	if (Key == EKeys::Tilde || Key == EKeys::F11 || (Key.IsModifierKey() && Event == IE_Pressed))
	{
		return false; // the engine's own
	}
	if (Event == IE_Axis)
	{
		return false; // or a stick would seem held where it last was
	}
	if (Key == EKeys::LeftMouseButton)
	{
		Click(); // a quick second click arrives as a double click
		return true;
	}
	if (Event != IE_Pressed && Event != IE_Repeat)
	{
		return true;
	}
	const APlayerController* Player = GetOwningPlayerController();
	if (Editing != EField::None)
	{
		FString& Line = FieldText(Editing);
		if (Key == EKeys::BackSpace)
		{
			Line.LeftChopInline(1);
			return true;
		}
		if (Key == EKeys::V && (Player->IsInputKeyDown(EKeys::LeftControl) || Player->IsInputKeyDown(EKeys::RightControl)))
		{
			FString Pasted;
			FPlatformApplicationMisc::ClipboardPaste(Pasted);
			for (const TCHAR Letter : Pasted.TrimStartAndEnd())
			{
				TypeChar(Letter);
			}
			return true;
		}
	}
	if (bStart || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (Event == IE_Pressed) FrontBack();
	}
	else if (Key == EKeys::Tab)
	{
		bEditNext = true;
		Editing = EField::None;
		Navigate(0, 1);
	}
	else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) Navigate(0, -1);
	else if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) Navigate(0, 1);
	else if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left) Navigate(-1, 0);
	else if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right) Navigate(1, 0);
	else if (Key == EKeys::Enter && Event == IE_Pressed && Editing != EField::None)
	{
		bSubmit = Page == EPage::Join;
		Editing = EField::None;
	}
	else if ((Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) && Event == IE_Pressed)
	{
		bPad = true;
		Accept();
	}
	return true;
}

bool AFlatlineHUD::TypeChar(TCHAR Letter)
{
	if (!IsFrontOpen() || Editing == EField::None)
	{
		return false;
	}
	FString& Line = FieldText(Editing);
	// These would break the line sent to the server.
	const bool bAllowed = Letter >= 32 && Letter != 127 && !FString(TEXT("?=#\"\\")).Contains(FString::Chr(Letter));
	if (bAllowed && Line.Len() < (Editing == EField::Address ? 60 : 24))
	{
		Line.AppendChar(Letter);
	}
	return true;
}

// ---- Drawing ----

bool AFlatlineHUD::Choice(float Y, const FString& Label, int32& Way, const FString& Value, bool bEnabled)
{
	Text(90, Y + 8, Label, Pale * (bEnabled ? 0.85f : 0.55f), 0.95f);
	const bool bLess = Button(400, Y, 40, 32, TEXT("<"), bEnabled);
	Panel(444, Y, 250, 32, Dark * 0.6f);
	Text(458, Y + 8, Value, Pale * (bEnabled ? 1.f : 0.55f), 0.95f);
	const bool bMore = Button(698, Y, 40, 32, TEXT(">"), bEnabled);
	Way = bMore ? 1 : bLess ? -1 : 0;
	return Way != 0;
}

void AFlatlineHUD::Field(float Y, const FString& Label, EField Which, const FString& Hint)
{
	const bool bMine = Editing == Which;
	const FString& Line = FieldText(Which);
	const bool bBlink = bMine && FMath::Fmod(GetWorld()->GetRealTimeSeconds(), 1.0) < 0.5;
	const bool bSecret = Which == EField::Password || Which == EField::HostPassword;
	const FString Shown = Line.IsEmpty() && !bMine ? Hint : (bSecret ? FString::ChrN(Line.Len(), TEXT('*')) : Line) + (bBlink ? TEXT("_") : TEXT(""));
	Text(90, Y + 8, Label, Pale * 0.85f, 0.95f);
	const int32 Index = Rects.Num();
	const bool bPressed = Button(400, Y, 338, 32, Shown, true, bMine ? FLinearColor(0.02f, 0.2f, 0.17f) : Dark);
	if (bPressed || (bEditNext && Focus == Index))
	{
		Editing = bMine && bPressed ? EField::None : Which;
	}
}

void AFlatlineHUD::DrawKeypad()
{
	// For a gamepad: enough to type an address.
	const TCHAR* Keys[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("9"), TEXT("."), TEXT("0"), TEXT(":") };
	for (int32 i = 0; i < 12; ++i)
	{
		if (Button(820 + (i % 3) * 64, 190 + (i / 3) * 50, 58, 44, Keys[i]))
		{
			FieldText(EField::Address).AppendChar(Keys[i][0]);
		}
	}
	if (Button(820, 390, 186, 40, TEXT("Delete")))
	{
		FieldText(EField::Address).LeftChopInline(1);
	}
}

void AFlatlineHUD::DrawFront()
{
	APlayerController& Player = *GetOwningPlayerController();
	UWorld& World = *GetWorld();
	const bool bMenuWorld = IsMenuWorld();
	Panel(-2000, -1000, 6000, 3000, FLinearColor(0, 0, 0, bMenuWorld ? 0.25f : 0.6f));
	Panel(-2000, -1000, 2780, 3000, FLinearColor(0.006f, 0.008f, 0.01f, 0.72f));
	Text(86, 60, TEXT("PROJECT FLATLINE"), Pale, 2.6f);
	Panel(90, 118, 420, 3, FLinearColor(0.5f, 0.04f, 0.03f));

	const bool bConnecting = Session::IsConnecting(World);
	if (bConnecting)
	{
		Text(90, 200, TEXT("Connecting..."), Teal, 1.3f);
		if (Button(90, 260, 220, 44, TEXT("Cancel")))
		{
			Session::Cancel(World);
		}
		return;
	}
	auto Item = [this](float Y, const TCHAR* Label) { return Button(90, Y, 330, 50, Label, true, Dark, 1.25f); };

	switch (Page)
	{
	case EPage::Main:
		if (Item(180, TEXT("Multiplayer"))) OpenFront(EPage::Join);
		else if (Item(244, TEXT("Host server"))) OpenFront(EPage::Host);
		else if (Item(308, TEXT("Settings"))) OpenFront(EPage::Settings);
		else if (Item(372, TEXT("Quit"))) UKismetSystemLibrary::QuitGame(&World, &Player, EQuitPreference::Quit, false);
		break;

	case EPage::Pause:
		if (World.GetNetMode() == NM_ListenServer)
		{
			if (OwnAddress.IsEmpty()) OwnAddress = Session::OwnAddress();
			Text(90, 140, FString::Printf(TEXT("You are hosting. Friends on your network join %s"), *OwnAddress), Pale * 0.8f, 0.9f);
		}
		if (Item(180, TEXT("Resume"))) OpenFront(EPage::None);
		else if (Item(244, TEXT("Settings"))) OpenFront(EPage::Settings);
		else if (Item(308, World.GetNetMode() == NM_ListenServer ? TEXT("Stop hosting") : TEXT("Leave"))) Session::Leave(Player);
		else if (Item(372, TEXT("Quit"))) UKismetSystemLibrary::QuitGame(&World, &Player, EQuitPreference::Quit, false);
		break;

	case EPage::Join:
	{
		UFlatlineSettings& Settings = UFlatlineSettings::Get();
		if (FieldText(EField::Address).IsEmpty() && Editing == EField::None && Settings.Recent.Num())
		{
			FieldText(EField::Address) = Settings.Recent[0];
		}
		Text(90, 138, TEXT("Join a server"), Teal, 1.2f);
		Field(190, TEXT("Address"), EField::Address, TEXT("192.168.1.20"));
		Field(232, TEXT("Password"), EField::Password, TEXT("none"));
		const FString Address = FieldText(EField::Address).TrimStartAndEnd();
		const bool bJoin = Button(400, 282, 338, 46, TEXT("Join"), !Address.IsEmpty(), FLinearColor(0.02f, 0.2f, 0.17f), 1.15f);
		if ((bJoin || bSubmit) && !Address.IsEmpty())
		{
			Session::Join(Player, Address, FieldText(EField::Password));
			if (Session::Problem().IsEmpty()) Settings.Remember(Address);
		}
		if (Settings.Recent.Num())
		{
			Text(90, 356, TEXT("Recent"), Pale * 0.8f, 0.95f);
			for (int32 i = 0; i < Settings.Recent.Num(); ++i)
			{
				if (Button(400, 350 + i * 38, 338, 32, Settings.Recent[i]))
				{
					FieldText(EField::Address) = Settings.Recent[i];
				}
			}
		}
		DrawKeypad();
		break;
	}

	case EPage::Host:
	{
		int32 Way = 0;
		Text(90, 138, TEXT("Host a server on this machine"), Teal, 1.2f);
		if (Choice(190, TEXT("Map"), Way, Maps[HostMap][0])) HostMap = 1 - HostMap;
		if (Choice(232, TEXT("Players at most"), Way, FString::FromInt(HostSize))) HostSize = Step<int32>(Sizes, HostSize, Way);
		Field(274, TEXT("Password"), EField::HostPassword, TEXT("none"));
		if (OwnAddress.IsEmpty()) OwnAddress = Session::OwnAddress();
		Text(90, 330, FString::Printf(TEXT("Friends on your network join %s"), *OwnAddress), Pale * 0.8f, 0.9f);
		Text(90, 352, TEXT("Over the internet: forward UDP port 7777 on your router"), Pale * 0.8f, 0.9f);
		if (Button(400, 392, 338, 46, TEXT("Start"), true, FLinearColor(0.02f, 0.2f, 0.17f), 1.15f))
		{
			Session::Host(Player, Maps[HostMap][1], HostSize, FieldText(EField::HostPassword));
		}
		break;
	}

	case EPage::Settings: DrawSettings(); break;
	default: break;
	}
	bSubmit = bEditNext = false;
	if (Page != EPage::Main && Page != EPage::Pause && Page != EPage::None && Button(90, 640, 160, 40, TEXT("Back")))
	{
		OpenFront(bMenuWorld ? EPage::Main : EPage::Pause);
	}
	if (!Session::Problem().IsEmpty() && bMenuWorld)
	{
		const float At = Page == EPage::Main ? 450 : 580;
		Panel(90, At, 648, 38, FLinearColor(0.16f, 0.05f, 0.01f));
		Panel(90, At, 4, 38, Amber);
		Text(106, At + 10, Session::Problem(), Amber);
	}
}

void AFlatlineHUD::DrawSettings()
{
	UFlatlineSettings& S = UFlatlineSettings::Get();
	int32 Way = 0;
	bool bChanged = false, bWindow = false;
	auto Percent = [](float Value) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100)); };
	const auto Slide = [&](float& Value, float By, float Low, float High) { Value = FMath::Clamp(FMath::RoundToFloat((Value + Way * By) / By) * By, Low, High); bChanged = true; };
	float Y = 134;
	auto Row = [&Y] { const float At = Y; Y += 37; return At; };

	Field(Row(), TEXT("Your name"), EField::Name, TEXT("the computer's name"));
	if (Editing != EField::Name && S.PlayerName != FieldText(EField::Name))
	{
		S.PlayerName = FieldText(EField::Name);
		bChanged = true;
	}

	const bool bFull = S.GetFullscreenMode() != EWindowMode::Windowed;
	const int32 Monitors = UFlatlineSettings::CountMonitors();
	if (Choice(Row(), TEXT("Window"), Way, bFull ? TEXT("Fullscreen") : TEXT("Window")))
	{
		S.SetFullscreenMode(bFull ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
		S.SetScreenResolution(bFull ? FIntPoint(1600, 900) : UFlatlineSettings::MonitorSize(S.Monitor));
		bWindow = true;
	}
	const FIntPoint Size = S.GetScreenResolution();
	if (Choice(Row(), TEXT("Window size"), Way, bFull ? FString(TEXT("whole monitor")) : FString::Printf(TEXT("%d x %d"), Size.X, Size.Y), !bFull))
	{
		S.SetScreenResolution(Step<FIntPoint>(WindowSizes, Size, Way));
		bWindow = true;
	}
	if (Choice(Row(), TEXT("Monitor"), Way, S.Monitor < 0 ? FString(TEXT("automatic")) : FString::Printf(TEXT("%d of %d"), S.Monitor + 1, Monitors), Monitors > 1))
	{
		S.Monitor = FMath::Clamp(S.Monitor + Way, 0, Monitors - 1);
		UFlatlineSettings::MoveToMonitor(S.Monitor);
		if (bFull)
		{
			S.SetScreenResolution(UFlatlineSettings::MonitorSize(S.Monitor));
			bWindow = true;
		}
		bChanged = true;
	}

	float Normal = 0, Scale = 0, Low = 0, High = 0;
	S.GetResolutionScaleInformationEx(Normal, Scale, Low, High);
	const TCHAR* Levels[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Very high") };
	const int32 Level = S.GetOverallScalabilityLevel();
	if (Choice(Row(), TEXT("Graphics"), Way, Level >= 0 && Level < 4 ? Levels[Level] : TEXT("Mixed")))
	{
		S.SetOverallScalabilityLevel(FMath::Clamp((Level < 0 || Level > 3 ? 3 : Level) + Way, 0, 3));
		S.SetResolutionScaleValueEx(Scale); // a level would change it too
		bChanged = true;
	}
	if (Choice(Row(), TEXT("Sharpness"), Way, Scale <= 0 ? FString(TEXT("automatic")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Scale))))
	{
		const float From = Scale <= 0 ? 100 : Scale;
		S.SetResolutionScaleValueEx(FMath::Clamp(FMath::RoundToFloat(From / 10) * 10 + Way * 10, 50.f, 100.f));
		bChanged = true;
	}
	const float Limit = S.GetFrameRateLimit();
	if (Choice(Row(), TEXT("Frame limit"), Way, Limit <= 0 ? FString(TEXT("none")) : FString::FromInt(FMath::RoundToInt(Limit))))
	{
		S.SetFrameRateLimit(Step<float>(Limits, Limit, Way));
		bChanged = true;
	}
	if (Choice(Row(), TEXT("V-Sync"), Way, S.IsVSyncEnabled() ? TEXT("on") : TEXT("off")))
	{
		S.SetVSyncEnabled(!S.IsVSyncEnabled());
		bChanged = true;
	}
	if (Choice(Row(), TEXT("Field of view"), Way, FString::FromInt(FMath::RoundToInt(S.FieldOfView)))) Slide(S.FieldOfView, 5, 80, 120);
	if (Choice(Row(), TEXT("Mouse speed"), Way, Percent(S.MouseSpeed))) Slide(S.MouseSpeed, 0.1f, 0.1f, 4);
	if (Choice(Row(), TEXT("Stick speed"), Way, Percent(S.StickSpeed))) Slide(S.StickSpeed, 0.1f, 0.1f, 4);
	if (Choice(Row(), TEXT("Invert up and down"), Way, S.bInvertLook ? TEXT("on") : TEXT("off")))
	{
		S.bInvertLook = !S.bInvertLook;
		bChanged = true;
	}
	if (Choice(Row(), TEXT("Volume"), Way, Percent(S.Volume))) Slide(S.Volume, 0.1f, 0, 1);

	if (bWindow)
	{
		S.ApplyResolutionSettings(false);
		S.ConfirmVideoMode();
	}
	if (bChanged || bWindow)
	{
		S.ApplyNonResolutionSettings();
		S.SaveSettings();
	}
}
