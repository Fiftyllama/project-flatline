#include "DevPilot.h"

#include "Brain.h"
#include "Device.h"
#include "CareComponent.h"
#include "Ballistics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "FlatlineHUD.h"
#include "FlatlineSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "Misc/CommandLine.h"
#include "PackComponent.h"
#include "Engine/GameViewportClient.h"
#include "Session.h"
#include "Round.h"
#include "Theatre.h"
#include "UnrealClient.h"
#include "WeaponComponent.h"

namespace
{
	FString PilotMode()
	{
		FString Mode;
		FParse::Value(FCommandLine::Get(), TEXT("FlatlinePilot="), Mode);
		return Mode;
	}
}

bool UDevPilot::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && !PilotMode().IsEmpty();
#endif
}

void UDevPilot::Gallery(AFlatlineCharacter& Me, APlayerController& Player)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bFront = GetWorld()->GetMapName().Contains(TEXT("Front"));
	auto Shot = [&](const FString& Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Gallery") / ((bFront ? TEXT("front_") : TEXT("range_")) + Name + TEXT(".png")), true, false); };
	if (Now < 4 || Now < NextShot)
	{
		return;
	}
	UWeaponComponent& Gun = *Me.GetWeapon();
	static const TCHAR* Guns[] = { TEXT("pistol"), TEXT("rifle"), TEXT("smg"), TEXT("mg") };
	const int32 Step = TourStep++;
	NextShot = Now + 0.5;
	if (bFront && Step < 10)
	{
		// A burst down the road, to see the tracers fly.
		if (Step == 0)
		{
			Me.ServerPlace(&Me, FVector(-30000, 0, 1));
			FPackItem Item = FPackItem::Make(TEXT("mg"));
			Item.bMag = Item.bChambered = true;
			Item.Rounds = 30;
			Me.GetPack()->EditGun(0) = Item;
			Gun.Hold(0);
			Player.SetControlRotation(FRotator(1.2, 0, 0));
			NextShot = Now + 1.5;
			return;
		}
		Gun.SetTrigger(Step < 9);
		Shot(FString::Printf(TEXT("tracer_%d"), Step));
		NextShot = Now + 0.03;
		return;
	}
	static int32 Side = 0;
	if (bFront && Step == 10 && Side < 34)
	{
		// The same from beside the road, 40 m ahead: here a tracer must cross the picture.
		--TourStep;
		if (Side++ == 0)
		{
			ACameraActor* Beside = GetWorld()->SpawnActor<ACameraActor>(FVector(-26000, -2200, 260), FRotator(0, 90, 0));
			Beside->GetCameraComponent()->SetFieldOfView(80);
			Beside->GetCameraComponent()->bConstrainAspectRatio = false;
			Player.bAutoManageActiveCameraTarget = false;
			Player.SetViewTarget(Beside);
			NextShot = Now + 2;
			return;
		}
		Gun.SetTrigger(Side < 32);
		Shot(FString::Printf(TEXT("side_%02d"), Side));
		NextShot = 0;
		return;
	}
	if (!bFront && Step < 4 * 9)
	{
		// Each gun: carried, over the sights, fired (three moments), worked or reloaded (three moments).
		const int32 Which = Step / 9, Moment = Step % 9;
		const int32 Slot = Which == 0 ? 1 : 0;
		const FString Name = FString::Printf(TEXT("%d_%s_%d"), Which, Guns[Which], Moment);
		switch (Moment)
		{
		case 0:
		{
			FPackItem Item = FPackItem::Make(Guns[Which]);
			Item.bMag = Item.bChambered = true;
			Item.Rounds = 20;
			Me.GetPack()->EditGun(Slot) = Item;
			Gun.Hold(Slot);
			Player.SetControlRotation(FRotator(-1, 8, 0));
			NextShot = Now + 0.9;
			break;
		}
		case 1: Shot(Name + TEXT("_carried")); Gun.bFocus = false; NextShot = Now + 0.3; break;
		case 2: Gun.bFocus = true; NextShot = Now + 0.8; break;
		case 3: Shot(Name + TEXT("_sights")); NextShot = Now + 0.3; break;
		case 4: Gun.SetTrigger(true); Shot(Name + TEXT("_fired")); NextShot = Now + 0.05; break;
		case 5: Shot(Name + TEXT("_recoil")); Gun.bFocus = false; NextShot = Now + (Which == 1 ? 0.95 : 0.3); break;
		case 6: Gun.SetTrigger(false); if (Which == 1) Gun.Cycle(); else Gun.Reload(); NextShot = Now + (Which == 1 ? 0.24 : Gun.GetSpec().ReloadSec * 0.3); break;
		case 7: Shot(Name + TEXT("_hands")); NextShot = Now + (Which == 1 ? 0.1 : Gun.GetSpec().ReloadSec * 0.3); break;
		default: Shot(Name + TEXT("_hands2")); NextShot = Now + 2.5; break;
		}
		return;
	}
	struct FView { const TCHAR* Name; FVector At; FVector To; };
	static const FView RangeViews[] = {
		{ TEXT("soldier_near"), FVector(-210, 60, 150), FVector(0, 0, 120) }, { TEXT("soldier_back"), FVector(190, 130, 160), FVector(0, 0, 120) },
		{ TEXT("face"), FVector(-75, 12, 170), FVector(0, 0, 168) }, { TEXT("theatre"), FVector(-900, 60, 175), FVector(-1500, 0, 95) },
		{ TEXT("machines"), FVector(-1230, 60, 165), FVector(-1600, 330, 110) }, { TEXT("machines2"), FVector(-1230, -60, 165), FVector(-1600, -330, 110) }, { TEXT("room"), FVector(500, -420, 170), FVector(1300, 0, 130) },
		{ TEXT("truck"), FVector(3250, -1500, 170), FVector(3900, -1950, 130) }, { TEXT("wreck"), FVector(3700, 1500, 165), FVector(4350, 1850, 110) }, { TEXT("overview"), FVector(-1500, -1700, 520), FVector(1800, 200, 80) } };
	static const FView FrontViews[] = {
		{ TEXT("base"), FVector(-52800, -2300, 520), FVector(-49300, 300, 60) }, { TEXT("gate"), FVector(-49900, 250, 165), FVector(-46000, 0, 150) }, { TEXT("road"), FVector(-30000, 120, 165), FVector(-20000, -300, 150) },
		{ TEXT("point"), FVector(-1500, -900, 240), FVector(0, 0, 100) }, { TEXT("field"), FVector(-22000, 5200, 165), FVector(-12000, 7000, 150) }, { TEXT("field2"), FVector(9000, -9000, 165), FVector(16000, -12500, 150) }, { TEXT("above"), FVector(-14000, -9000, 2600), FVector(0, 0, 0) } };
	const TConstArrayView<FView> Views = bFront ? TConstArrayView<FView>(FrontViews) : TConstArrayView<FView>(RangeViews);
	const int32 View = (Step - (bFront ? 10 : 36)) / 2;
	if (View >= Views.Num())
	{
		UE_LOG(LogFlatline, Log, TEXT("MEDIC done failures=0 frame_ms=%.1f"), 1000 * FApp::GetDeltaTime());
		NextShot = Now + 1000;
		return;
	}
	if ((Step - (bFront ? 10 : 36)) % 2 == 0)
	{
		static TWeakObjectPtr<ACameraActor> Eye;
		if (!Eye.IsValid())
		{
			Eye = GetWorld()->SpawnActor<ACameraActor>();
			Eye->GetCameraComponent()->SetFieldOfView(80);
			Eye->GetCameraComponent()->bConstrainAspectRatio = false;
			Player.bAutoManageActiveCameraTarget = false;
		}
		Eye->SetActorLocationAndRotation(Views[View].At, (Views[View].To - Views[View].At).Rotation());
		Player.SetViewTarget(Eye.Get());
		NextShot = Now + 1.4;
	}
	else
	{
		Shot(Views[View].Name);
	}
}

void UDevPilot::Poses(AFlatlineCharacter& Me, APlayerController& Player)
{
	const double Now = GetWorld()->GetTimeSeconds();
	static ACameraActor* Eye = nullptr;
	static AFlatlineCharacter* Mate = nullptr;
	static TArray<AFlatlineCharacter*> Line;
	static double Began = 0;
	if (Now < 3)
	{
		return;
	}
	if (!Eye)
	{
		Eye = GetWorld()->SpawnActor<ACameraActor>();
		Eye->GetCameraComponent()->SetFieldOfView(55);
		Eye->GetCameraComponent()->bConstrainAspectRatio = false;
		Player.bAutoManageActiveCameraTarget = false;
		Player.SetViewTarget(Eye);
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->GetController() && !It->bPatrol) Mate = *It;
		}
		Me.ServerPlace(&Me, FVector(0, -700, 1));
		Began = Now;
	}
	EStance& Stance = Me.GetFlatlineMovement()->WantedStance;
	const FVector Ahead = Me.GetActorForwardVector();
	const FVector Beside = Me.GetPose().Feet + Ahead * 75;
	auto Haul = [&](EHaul How) { Me.GetHaul()->ServerHaul(Mate, How); };
	struct FMoment { const TCHAR* Name; double At; TFunction<void()> Start; bool bWalk; double Aside; };
	const FMoment Moments[] = {
		{ TEXT("lineup"), 2.0, [&] {
			for (int32 i = 0; i < 9; ++i)
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AFlatlineCharacter* One = GetWorld()->SpawnActor<AFlatlineCharacter>(FVector(1000 + 85 * (i % 3) + 270 * (i / 3), -900, 92), FRotator(0, -90, 0), Params);
				One->SetBodySide(i < 3 ? 1 : i < 6 ? 2 : 1 + i % 2);
				if (i >= 6) One->SetWorn(i == 6 ? EGear::Vest : i == 7 ? EGear::Pack : EGear::Vest | EGear::Helmet | EGear::Pack);
				Line.Add(One);
			}
		}, false, 0 },
		{ TEXT("lineup_back"), 1.0, nullptr, false, 0 },
		{ TEXT("stand"), 1.5, [&] { for (AFlatlineCharacter* One : Line) One->Destroy(); Line.Reset(); }, false, 1 },
		{ TEXT("reload1"), 0.55, [&] { Me.GetPack()->EditGun(0).Rounds = 0; Me.GetWeapon()->Reload(); }, false, 1 }, { TEXT("reload2"), 0.5, nullptr, false, 1 }, { TEXT("reload3"), 0.5, nullptr, false, 1 }, { TEXT("reload4"), 0.4, nullptr, false, 1 },
		{ TEXT("bolt"), 0.25, [&] { Me.GetWeapon()->ResetWeapons(); Me.GetPack()->EditGun(0).bChambered = false; Me.GetWeapon()->Cycle(); }, false, 1 },
		{ TEXT("run1"), 1.0, nullptr, true, 1 }, { TEXT("run2"), 0.15, nullptr, true, 1 }, { TEXT("run3"), 0.15, nullptr, true, 1 },
		{ TEXT("crouch"), 1.2, [&] { Stance = EStance::Crouch; }, false, 1 }, { TEXT("crouch_front"), 0.3, nullptr, false, -0.6 },
		{ TEXT("prone"), 2.0, [&] { Stance = EStance::Prone; }, false, 1 },
		{ TEXT("fall1"), 0.25, [&] { Stance = EStance::Crouch; Me.ServerPlace(Mate, Beside); Me.ServerHurt(Mate, static_cast<uint8>(Flatline::Medical::ERegion::Chest), 0, EHurt::Arrest); Me.ServerHurt(Mate, static_cast<uint8>(Flatline::Medical::ERegion::LegL), 16, 0); }, false, 1 },
		{ TEXT("fall2"), 0.2, nullptr, false, 1 }, { TEXT("down"), 1.5, nullptr, false, 1 },
		{ TEXT("treat"), 1.0, [&] { Me.GetCare()->ServerStart(Mate, static_cast<uint8>(Flatline::Content::ECareAction::Tourniquet), static_cast<uint8>(Flatline::Medical::ERegion::LegL), NAME_None); }, false, 1 },
		{ TEXT("treat_front"), 0.3, nullptr, false, -0.6 },
		{ TEXT("cpr"), 1.0, [&] { Me.GetCare()->ServerCancel(); Me.GetCare()->ServerStart(Mate, static_cast<uint8>(Flatline::Content::ECareAction::Cpr), 0, NAME_None); }, false, 1 },
		{ TEXT("drag"), 1.5, [&] { Me.GetCare()->ServerCancel(); Haul(EHaul::Drag); Player.SetControlRotation(FRotator(0, Me.GetActorRotation().Yaw + 120, 0)); }, true, 1 }, { TEXT("drag_front"), 0.4, nullptr, true, -0.6 },
		{ TEXT("carry"), 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Drag); Haul(EHaul::Carry); Stance = EStance::Stand; }, true, 1 },
		{ TEXT("legless"), 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); Me.ServerHurt(Mate, static_cast<uint8>(Flatline::Medical::ERegion::LegR), 80, EHurt::Blast); }, false, 1 } };
	if (TourStep >= UE_ARRAY_COUNT(Moments))
	{
		if (HeldSince == 0)
		{
			HeldSince = 1;
			UE_LOG(LogFlatline, Log, TEXT("MEDIC done failures=0"));
		}
		return;
	}
	const FMoment& Moment = Moments[TourStep];
	if (!bEntered)
	{
		bEntered = true;
		if (Moment.Start) Moment.Start();
	}
	if (Moment.bWalk) Me.AddMovementInput(Ahead);
	const FVector Middle = Me.GetPose().Feet + Ahead * 25 + FVector(0, 0, 80);
	const FVector From = Middle + (Me.GetActorRightVector() * Moment.Aside + Ahead * (Moment.Aside > 0 ? 0.45 : 1.0)).GetSafeNormal() * 330 + FVector(0, 0, 45);
	Eye->SetActorLocationAndRotation(From, (Middle - From).Rotation());
	if (Moment.Aside == 0)
	{
		Eye->SetActorLocationAndRotation(FVector(1355, TourStep ? -100 : -1700, 135), FRotator(-3, TourStep ? -90 : 90, 0));
	}
	if (Now - Began > Moment.At)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Gallery") / (TEXT("pose_") + FString(Moment.Name) + TEXT(".png")), false, false);
		UE_LOG(LogFlatline, Log, TEXT("POSE %s note=%s hands=%s mate_conscious=%d job=%d load=%d"), Moment.Name, *Me.GetCare()->GetNote(), *Me.GetShownReach(), Mate && Mate->GetMedical()->IsConscious(), Me.GetCare()->IsBusy(), Me.GetHaul()->IsHauling());
		++TourStep;
		bEntered = false;
		Began = Now;
	}
}

void UDevPilot::Menu(AFlatlineController& Player)
{
	// Static: the run goes through several worlds.
	static int32 At = 0, Bad = 0;
	static double Next = 0, Since = 0;
	const double Now = FPlatformTime::Seconds();
	Since = Since ? Since : Now;
	Next = Next ? Next : Now + 3;
	if (Now < Next)
	{
		return;
	}
	AFlatlineHUD& Hud = *CastChecked<AFlatlineHUD>(Player.GetHUD());
	const bool bMenuWorld = GetWorld()->GetMapName().Contains(TEXT("Menu"));
	const bool bSoldier = Player.GetPawn() && Player.GetPawn()->IsA<AFlatlineCharacter>();
	const FString& Problem = Flatline::Session::Problem();
	auto Tap = [&](const FKey& Key, int32 Times = 1)
	{
		for (; Times > 0; --Times)
		{
			Player.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1));
			Player.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0));
		}
	};
	auto Type = [&](const FString& Line) { for (const TCHAR Letter : Line) GetWorld()->GetGameViewport()->InputChar(GetWorld()->GetGameViewport()->Viewport, 0, Letter); };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Menu") / Name, true, false); };
	auto Expect = [&](const TCHAR* What, bool bOk) { Bad += !bOk; UE_LOG(LogFlatline, Log, TEXT("MEDIC %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), What); };
	// Waits for something slow, up to a limit.
	auto Ready = [&](bool bDone) { return bDone || Now - Since > 40; };
	auto Go = [&](double Seconds = 0.6) { ++At; Next = Now + Seconds; Since = Now; };
	static bool WasFull = false, S_Rate = false;
	static uint64 Frames0 = 0;
	static double Clock0 = 0;
	int32 Port = 7777;
	FParse::Value(FCommandLine::Get(), TEXT("FlatlineTestPort="), Port);
	using EPage = AFlatlineHUD::EPage;
	switch (At)
	{
	case 0: Expect(TEXT("starts in the main menu"), bMenuWorld && Hud.GetPage() == EPage::Main); Expect(TEXT("the menu fills any screen shape"), !Player.PlayerCameraManager->GetCameraCacheView().bConstrainAspectRatio); Shot(TEXT("1_main.png")); Go(); break;
	case 1: Tap(EKeys::Down); Go(0.2); break;
	case 2: Tap(EKeys::Down); Go(0.2); break;
	case 3: Tap(EKeys::Enter); Go(); break;
	case 4: Expect(TEXT("settings open"), Hud.GetPage() == EPage::Settings); Shot(TEXT("2_settings.png")); Go(); At = 40; break;
	// Changing the window from its own settings page: the page is being drawn while it happens.
	case 40: Tap(EKeys::Down); Go(0.3); break;
	case 41: WasFull = UFlatlineSettings::Get().GetFullscreenMode() != EWindowMode::Windowed; Tap(EKeys::Enter); Go(2); break;
	case 42: Expect(TEXT("the window setting changes without a crash"), (UFlatlineSettings::Get().GetFullscreenMode() != EWindowMode::Windowed) != WasFull && Hud.GetPage() == EPage::Settings); Shot(TEXT("2b_window.png")); Go(); break;
	case 43: Tap(EKeys::Enter); Go(2); break;
	case 44: Expect(TEXT("and back"), (UFlatlineSettings::Get().GetFullscreenMode() != EWindowMode::Windowed) == WasFull && Hud.GetPage() == EPage::Settings);
		{
			// Every graphics level can be reached, also with a render resolution of one's own.
			UFlatlineSettings& S = UFlatlineSettings::Get();
			const int32 Was = S.GetGraphics();
			S.SetResolutionScaleValueEx(80);
			S.SetGraphics(3);
			for (int32 i = 0; i < 3; ++i) S.SetGraphics(S.GetGraphics() - 1);
			Expect(TEXT("graphics go down to low"), S.GetGraphics() == 0 && S.GetTextureQuality() == 0);
			S.SetGraphics(Was);
			S.SetResolutionScaleValueEx(100);
		}
		S_Rate = UFlatlineSettings::Get().bShowRate; UFlatlineSettings::Get().bShowRate = true; UFlatlineSettings::Get().SetFrameRateLimit(60); UFlatlineSettings::Get().ApplySoon(false); Frames0 = GFrameCounter; Clock0 = FPlatformTime::Seconds(); Go(3); break;
	case 45: { const double Rate = (GFrameCounter - Frames0) / (FPlatformTime::Seconds() - Clock0); Expect(*FString::Printf(TEXT("a limit of 60 holds: %.1f"), Rate), Rate > 40 && Rate < 63); }
		Shot(TEXT("2c_rate.png")); Go(); break;
	case 46: UFlatlineSettings::Get().bShowRate = S_Rate; UFlatlineSettings::Get().SetFrameRateLimit(0); UFlatlineSettings::Get().ApplySoon(false); Go(); At = 5; break;
	case 5: Tap(EKeys::Escape); Go(); break;
	case 6: Expect(TEXT("Esc goes back"), Hud.GetPage() == EPage::Main); Tap(EKeys::Down); Go(0.2); break;
	case 7: Tap(EKeys::Enter); Go(); break;
	case 8: Expect(TEXT("host page opens"), Hud.GetPage() == EPage::Host); Shot(TEXT("3_host.png")); Go(); break;
	case 9: Tap(EKeys::Gamepad_FaceButton_Right); Go(); break;
	case 10: Tap(EKeys::Gamepad_FaceButton_Bottom); Go(); break;
	case 11: Expect(TEXT("a gamepad opens the join page"), Hud.GetPage() == EPage::Join); Tap(EKeys::Enter); Go(0.3); break;
	case 12: Tap(EKeys::BackSpace, 60); Type(FString::Printf(TEXT("127.0.0.1:%d"), Port)); Go(); break;
	case 13: Shot(TEXT("4_join.png")); Go(); break;
	case 14: Tap(EKeys::Enter); Go(1); break;
	case 15: if (Ready(!Problem.IsEmpty() && bMenuWorld)) { Expect(TEXT("refused without the password, and told why"), Problem.Contains(TEXT("needs a password")) && !bSoldier); Go(2); } break;
	case 16: Shot(TEXT("5_refused.png")); Go(); break;
	case 17: if (Hud.GetPage() == EPage::Main) Tap(EKeys::Enter); Go(); break;
	case 18: Tap(EKeys::Enter); Go(0.3); break;
	case 19: Tap(EKeys::BackSpace, 60); Type(FString::Printf(TEXT("localhost:%d"), Port)); Go(0.3); break;
	case 20: Tap(EKeys::Tab); Go(0.3); break;
	case 21: Shot(TEXT("5b_password.png")); Go(0.3); break;
	case 22: Type(TEXT("secret")); Go(0.3); break;
	case 23: Tap(EKeys::Enter); Go(1); break;
	case 24: if (Ready(bSoldier)) { Expect(TEXT("joins by name with the password"), bSoldier && GetWorld()->GetNetMode() == NM_Client); Expect(TEXT("the mouse looks around at once after joining"), GetWorld()->GetGameViewport()->GetMouseCaptureMode() == EMouseCaptureMode::CapturePermanently || GetWorld()->GetGameViewport()->GetMouseCaptureMode() == EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown); Go(2); } break;
	case 25: Tap(EKeys::Escape); Go(); break;
	case 26: Expect(TEXT("Esc pauses"), Hud.GetPage() == EPage::Pause); Shot(TEXT("6_pause.png")); Tap(EKeys::Down); Go(0.3); break;
	case 27: Tap(EKeys::Down); Go(0.2); break;
	case 28: Tap(EKeys::Enter); Go(2); break;
	case 29: if (Ready(bMenuWorld)) { Expect(TEXT("leaving returns to the menu"), bMenuWorld && Problem.IsEmpty()); Go(2); } break;
	case 30: Tap(EKeys::Down); Go(0.2); break;
	case 31: Tap(EKeys::Enter); Go(); break;
	case 32: Tap(EKeys::Down, 1); Go(0.2); break;
	case 33: Tap(EKeys::Down, 1); Go(0.2); break;
	case 34: Tap(EKeys::Down, 1); Go(0.2); break;
	case 35: Tap(EKeys::Enter); Go(2); break;
	case 36: if (Ready(bSoldier)) { Expect(TEXT("hosting starts a round"), bSoldier && GetWorld()->GetNetMode() == NM_ListenServer); Expect(TEXT("the mouse looks around at once after hosting"), GetWorld()->GetGameViewport()->GetMouseCaptureMode() == EMouseCaptureMode::CapturePermanently || GetWorld()->GetGameViewport()->GetMouseCaptureMode() == EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown); Go(2); } break;
	case 37: Tap(EKeys::Gamepad_Special_Right); Go(1); break;
	case 38: Shot(TEXT("7_hosting.png")); Go(); break;
	case 39: UE_LOG(LogFlatline, Log, TEXT("MEDIC done failures=%d"), Bad); ++At; break;
	default: break;
	}
}

/** -FlatlineFar=90: the shooting test at that many metres, on the Front map. */
static double FarCm()
{
	double Metres = 0;
	FParse::Value(FCommandLine::Get(), TEXT("FlatlineFar="), Metres);
	return Metres * 100;
}

void UDevPilot::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	APlayerController* Player = World->GetFirstPlayerController();
	if (PilotMode() == TEXT("menu"))
	{
		if (AFlatlineController* Mine = Cast<AFlatlineController>(Player); Mine && Mine->GetHUD())
		{
			Menu(*Mine);
		}
		return;
	}
	if (ABrainView* Brain = Player ? Cast<ABrainView>(Player->GetPawn()) : nullptr)
	{
		if (PilotMode() == TEXT("stored"))
		{
			Stored(*Brain);
			return;
		}
		if (World->GetTimeSeconds() > NextReport)
		{
			NextReport = World->GetTimeSeconds() + 1;
			UE_LOG(LogFlatline, Log, TEXT("BRAIN place=%d cooled=%d damage=%.2f watching=%s own=%d"), static_cast<int32>(Brain->GetPlace()), Brain->IsCooled(), Brain->GetDamage(), *GetNameSafe(Brain->GetWatching()), Brain->IsWatchingBrain());
			bWasBrain = true;
			if (PilotMode() == TEXT("tour"))
			{
				++Stock;
				if (Stock == 3 || Stock == 6)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Tour") / (Stock == 3 ? TEXT("90_brain_view.png") : TEXT("91_brain_watching.png")), true, false);
				}
				if (Stock == 4) Brain->ServerNext();
				if (Stock == 8) Brain->ServerNewBody();
			}
			else if (++Stock % 5 == 0)
			{
				Brain->ServerNext();
			}
		}
		return;
	}
	AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
	if (!Me || !Me->GetPlayerState())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const FString Mode = PilotMode();
	if (Mode == TEXT("gallery"))
	{
		Gallery(*Me, *Player);
		return;
	}
	if (Mode == TEXT("poses"))
	{
		Poses(*Me, *Player);
		return;
	}
	if (Mode == TEXT("tour"))
	{
		Tour(*Me, *Player);
		return;
	}
	AFlatlineCharacter* Other = nullptr;
	for (TActorIterator<AFlatlineCharacter> It(World); It; ++It)
	{
		if (*It != Me && It->GetPlayerState())
		{
			Other = *It;
		}
	}
	if (Other)
	{
		Partner = Other;
	}
	Other = Partner.Get();

	if (Mode == TEXT("attack"))
	{
		static const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("RoundShots"));
		if (bShots && Now > NextShot)
		{
			NextShot = Now + 6;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Round") / FString::Printf(TEXT("%03d.png"), FMath::RoundToInt(Now)), true, false);
		}
		Attack(*Me);
	}
	if (Mode == TEXT("crowd"))
	{
		Crowd(*Me);
	}
	if (Mode == TEXT("items") && Other)
	{
		Items(*Me, *Other);
	}
	if (Mode == TEXT("devices") && Other)
	{
		Devices(*Me, *Other);
	}
	if (Mode == TEXT("leader"))
	{
		Leader(*Me);
	}
	if (Mode == TEXT("leaver") && Stock == 0 && Me->CanChooseRole() && Me->GetSide())
	{
		Stock = 1;
		Me->GetPack()->ServerChooseRole(2);
		HeldSince = Now;
	}
	if (Mode == TEXT("leaver"))
	{
		// The first game fires a few rounds; the later ones must know how many are left.
		const bool bFire = Stock == 1 && Now > HeldSince + 4 && Now < HeldSince + 6;
		if (bFire) Player->SetControlRotation(FRotator(70, 90, 0));
		Me->GetWeapon()->SetTrigger(bFire && FMath::Fmod(Now, 0.4) < 0.2);
		if (Now > NextReport)
		{
			NextReport = Now + 1;
			UE_LOG(LogFlatline, Log, TEXT("LEAVER rounds=%d,%d items=%d conscious=%d"), Me->GetPack()->GetGun(0).Rounds, Me->GetPack()->GetGun(1).Rounds, Me->GetPack()->GetItems().Num(), Me->GetMedical()->IsConscious());
		}
	}
	if (Mode == TEXT("slots"))
	{
		Slots(*Me);
	}
	if (Mode == TEXT("buyer"))
	{
		if (Stock == 0 && Me->CanChooseRole() && Me->GetSide())
		{
			Stock = 1;
			Me->GetPack()->ServerChooseRole(Flatline::Content::GetMedicalTables()->Roles.IndexOfByPredicate([](const auto& Role) { return Role.bSpends; }));
		}
		// Stands idle until someone has stood in for a while, then looks around again.
		bool bReplaced = false;
		for (const APlayerState* Player2 : World->GetGameState()->PlayerArray)
		{
			const AFlatlinePlayerState* Mate = Cast<AFlatlinePlayerState>(Player2);
			bReplaced |= Mate && Mate->bActing && Mate->Side == Me->GetSide();
		}
		HeldSince = bReplaced && Me->GetMedical()->IsConscious() ? (HeldSince > 0 ? HeldSince : Now) : 0;
		if (HeldSince > 0 && Now > HeldSince + 5)
		{
			Player->SetControlRotation(FRotator(0, Now * 40, 0));
		}
	}
	if (Mode == TEXT("defend"))
	{
		Defend(*Me);
	}
	if (Mode == TEXT("transplant") && Other)
	{
		Transplant(*Me, *Other);
	}
	if (Mode == TEXT("nugget") && !bWasBrain && Stock == 0)
	{
		Stock = 1;
		Me->GetPack()->ServerChooseRole(2);
	}
	if (Mode == TEXT("nugget") && bWasBrain && Me->GetMedical()->IsConscious())
	{
		// In the new body: get up and walk away from the table.
		Me->GetHaul()->Struggle();
		if (!Me->GetHaul()->IsHeld()) Me->AddMovementInput(FVector(0, Me->GetActorLocation().Y < 280 ? 1 : 0, 0));
		if (Now > NextShot)
		{
			NextShot = Now + 0.5;
			const FOwnVitals& V = Me->GetMedical()->GetVitals();
			UE_LOG(LogFlatline, Log, TEXT("NEWBODY arms=%d crawl=%d legs=%d blood=%d pain=%d oxy=%d missing=%d tick=%d stance=%d held=%d speed=%.0f weapon=%d"), V.Arms, V.bCrawlOnly, V.LegLoad, V.BloodMl, V.Pain, V.Oxygen, Me->GetMedical()->GetVisible().Missing,
				Me->GetFlatlineMovement()->IsComponentTickEnabled(), static_cast<int32>(Me->GetFlatlineMovement()->GetStance()), Me->GetHaul()->IsHeld(), Me->GetVelocity().Size2D(), Me->GetWeapon()->GetGun().Rounds);
		}
	}
	if (Mode == TEXT("surgeon") && Other)
	{
		Surgeon(*Me, *Other);
	}
	if (Mode == TEXT("medic") && Other)
	{
		Medic(*Me, *Other);
	}
	if (Mode == TEXT("idle"))
	{
		if (!Me->GetMedical()->IsConscious())
		{
			Player->SetControlRotation(FRotator(-15, Now * 60, 0)); // looks around
			if (Now > NextShot)
			{
				NextShot = Now + 2;
				Me->ServerWatchNext();
			}
		}
		// Puts up with being moved for a while, then acts.
		HeldSince = Me->GetHaul()->GetBearer() && Me->GetMedical()->IsConscious() ? (HeldSince > 0 ? HeldSince : Now) : 0;
		if (HeldSince > 0 && Now > HeldSince + 2)
		{
			Me->GetHaul()->Struggle();
		}
	}
	if (Mode == TEXT("strafe"))
	{
		const bool bRight = FMath::Fmod(Now, 3.0) < 1.5;
		Me->AddMovementInput(FarCm() > 0 ? FVector(0, 1, 0) : FVector(1, 0, 0), bRight ? 1 : -1); // across the line of fire
		const bool bLow = FParse::Param(FCommandLine::Get(), TEXT("FlatlineAimLow"));
		if ((!Me->GetMedical()->IsConscious() || Me->GetMedical()->GetVitals().Pain >= (bLow ? 1 : 40) || (bLow && Me->GetMedical()->GetVitals().LegLoad > 0)) && Now > NextShot) // pain or a bad leg would slow the target
		{
			NextShot = Now + 1;
			Me->ServerResetRange();
		}
	}
	else if (Mode == TEXT("shoot") && Other)
	{
		const FVector Chest = Other->GetPose().Feet + FVector(0, 0, Other->GetPose().Stature * (FParse::Param(FCommandLine::Get(), TEXT("FlatlineAimLow")) ? 0.25 : 0.72)); // the knees, or the chest
		if (const double Far = FarCm(); Far > 0 && FMath::Abs(FVector::Dist2D(Me->GetActorLocation(), Other->GetActorLocation()) - Far) > 1500 && Now > NextShot)
		{
			NextShot = Now + 3;
			Me->ServerPlace(Me, FVector(-Far / 2, 0, 1));
			Me->ServerPlace(Other, FVector(Far / 2, -350, 1));
			Me->GetPack()->ServerGive(TEXT("pistol"));
		}
		// Ahead of the runner and over them, as far as the bullet takes to get there.
		Player->SetControlRotation((Flatline::Ballistics::Lead(Me->GetEyeLocation(), Chest, Other->GetVelocity(), Me->GetWeapon()->GetSpec().SpeedCm) - Me->GetEyeLocation()).Rotation());
		if (Now > NextShot && Other->GetMedical()->IsConscious() && Other->GetVelocity().Size2D() > 400)
		{
			NextShot = Now + 0.4;
			if (Me->GetWeapon()->GetSlot() != 1)
			{
				Me->GetWeapon()->Select(1); // the pistol
			}
			else if (Me->GetWeapon()->GetGun().Rounds == 0)
			{
				if (FarCm() > 0)
				{
					Me->GetPack()->ServerGive(TEXT("pistol"));
				}
				Me->GetWeapon()->Reload();
				NextShot = Now + 2;
			}
			else
			{
				Me->GetWeapon()->SetTrigger(true);
				Me->GetWeapon()->SetTrigger(false);
			}
		}
	}

	if (const FHandling* Hands = Other ? &Other->GetWeapon()->GetHandling() : nullptr; Hands && Hands->Kind == EHandling::Reload && Other->GetMotion().bArmed && Other->GetBodyTime() < Hands->StartedAt + Hands->Seconds)
	{
		HandsSeen = 1; // the other one is changing a magazine, as shown here
	}
	if (Now > NextReport)
	{
		NextReport = Now + 1;
		const FOwnVitals& V = Me->GetMedical()->GetVitals();
		UE_LOG(LogFlatline, Log, TEXT("VIEW conscious=%d watching=%s"), Me->GetMedical()->IsConscious(), *GetNameSafe(Me->GetWatched()));
		UE_LOG(LogFlatline, Log, TEXT("PILOT %s pos=%s speed=%.0f blood=%d oxy=%d bleed=%d conscious=%d ping=%.0f other_bleeding=%d other_conscious=%d other_blood_known=%d other_pos=%s other_hands=%d"),
			*Mode, *Me->GetActorLocation().ToCompactString(), Me->GetVelocity().Size2D(), V.BloodMl, V.Oxygen, V.BleedMlMin, Me->GetMedical()->IsConscious(),
			Me->GetPlayerState()->GetPingInMilliseconds(), Other ? Other->GetMedical()->GetVisible().Bleeding : -1,
			Other ? Other->GetMedical()->IsConscious() : -1, Other ? Other->GetMedical()->GetVitals().BloodMl : -1,
			Other ? *Other->GetActorLocation().ToCompactString() : TEXT("-"),
			HandsSeen);
		HandsSeen = 0;
	}
}

void UDevPilot::Check(const TCHAR* What, bool bOk)
{
	Failures += bOk ? 0 : 1;
	UE_LOG(LogFlatline, Log, TEXT("MEDIC %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), What);
}

void UDevPilot::Transplant(AFlatlineCharacter& Me, AFlatlineCharacter& Patient)
{
	using namespace Flatline::Medical;
	using EAction = Flatline::Content::ECareAction;
	AMachine* Grower = nullptr;
	for (TActorIterator<AMachine> It(GetWorld()); It; ++It)
	{
		Grower = It->Kind == EMachine::Bodies ? *It : Grower;
	}
	if (!Grower)
	{
		return;
	}
	const double Growing = Flatline::Content::GetMedicalTables()->BodySeconds;
	AFlatlineCharacter& Body = Donor.IsValid() ? *Donor : Patient; // the grown body, once there is one
	UCareComponent& Care = *Me.GetCare();
	UPackComponent& Pack = *Me.GetPack();
	const FExamReport& Exam = Care.GetExam();
	const uint8 Head = static_cast<uint8>(ERegion::Head), Brain = static_cast<uint8>(EOrgan::Brain);
	auto Do = [&](EAction Action, uint8 Arg = 0, FName Item = NAME_None) { Care.ServerStart(&Body, static_cast<uint8>(Action), Arg, Item); };
	const FPilotStep Steps[] = {
		{ 2, [&] { Pack.ServerChooseRole(2); Me.ServerPlace(&Me, Grower->GetActorLocation() + FVector(150, 0, 1)); }, nullptr, [&] { Pack.ServerOrder(Grower, TEXT("body")); } },
		{ Growing + 3, nullptr, nullptr, [&]
		{
			for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
			{
				if (!It->GetPlayerState() && *It != &Patient && FVector::Dist2D(It->GetActorLocation(), Grower->GetActorLocation()) < 200) Donor = *It;
			}
			Check(TEXT("the machine grew a body"), Donor.IsValid() && !Donor->GetMedical()->IsConscious() && Donor->GetMedical()->GetVisible().Missing == 0 && !Grower->IsBusy());
		} },
		{ 2, [&] { Me.ServerPlace(&Me, FVector(-1250, 0, 1)); Me.ServerPlace(&Patient, FVector(-1190, 100, 1)); Me.ServerPlace(&Body, FVector(-1150, -60, 1)); }, nullptr, nullptr },
		{ 2, [&] { for (const ERegion Limb : { ERegion::ArmL, ERegion::ArmR, ERegion::LegL, ERegion::LegR }) Me.ServerHurt(&Patient, static_cast<uint8>(Limb), 80, EHurt::Blast); }, nullptr, [&] { Check(TEXT("the player has no limbs left"), Patient.GetMedical()->GetVisible().Missing == 0b1111000); } },
		{ 2, [&] { Me.ServerHurt(&Patient, Head, 0, EHurt::Extract); }, nullptr, [&] { for (AItemPickup* Pickup : Pack.GetReachablePickups()) { if (Pickup->Stack.Item == TEXT("brain")) Pack.PickUp(Pickup); } } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("carrying the player's brain"), Pack.Count(TEXT("brain")) == 1 && !Patient.GetPlayerState()); } },
		{ 1.5, [&] { Me.GetHaul()->ServerHaul(&Body, EHaul::Carry); }, nullptr, [&] { Check(TEXT("carrying the healthy body"), Me.GetHaul()->GetLoad() == &Body); } },
		{ 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); }, nullptr, [&] { Check(TEXT("healthy body on the table"), Body.GetHaul()->GetTable() != nullptr); Care.ServerExamine(&Body); } },
		{ 9.5, [&] { Do(EAction::Open, Head); }, nullptr, nullptr },
		{ 10, [&] { Do(EAction::ReplaceOrgan, Brain, TEXT("brain")); }, nullptr, [&] { Check(TEXT("the player is in the other body"), Body.GetPlayerState() != nullptr && !(Exam.OrgansMissing & (1 << Brain))); } },
		{ 9, [&] { Do(EAction::Close, Head); }, nullptr, nullptr },
		{ 6, [&] { Do(EAction::Defib); Mark = Body.GetActorLocation(); }, nullptr, [&] { Check(TEXT("still a doctor"), Body.GetPack()->GetRole() == 2 && Body.GetPack()->GetTier() == 3); Check(TEXT("alive, with all limbs"), Body.GetMedical()->IsConscious() && Body.GetMedical()->GetVisible().Missing == 0); } },
		{ 8, nullptr, nullptr, [&] { Check(TEXT("gets off the table and walks in it"), !Body.GetHaul()->IsHeld() && FVector::Dist2D(Body.GetActorLocation(), Mark) > 250); } },
		{ 45, nullptr, nullptr, [&] { Check(TEXT("stands upright once its oxygen recovers"), Body.GetFlatlineMovement()->GetStance() == EStance::Stand); } },
	};
	RunSteps(Steps);
}

void UDevPilot::Defend(AFlatlineCharacter& Me)
{
	// Stays out of the zone until the enemy has held it for a while, steps in to stop the clock, then leaves again.
	const AFlatlineGameState* State = GetWorld()->GetGameState<AFlatlineGameState>();
	const ABaseZone* Zone = Me.GetSide() ? ABaseZone::Find(*GetWorld(), Me.GetSide()) : nullptr;
	if (!State || !Zone)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Mine = Me.GetSide() - 1;
	if (HeldSince == 0 && State->Held[Mine] >= 8)
	{
		HeldSince = Now;
	}
	const FVector Out = Zone->GetActorLocation() - Me.GetActorLocation();
	const bool bGoIn = HeldSince > 0 && Now < HeldSince + 14;
	if (bGoIn ? Out.Size2D() > 350 : HeldSince > 0 && Out.Size2D() < 900)
	{
		Me.AddMovementInput(Out.GetSafeNormal2D() * (bGoIn ? 1 : -1));
	}
}

void UDevPilot::Crowd(AFlatlineCharacter& Me)
{
	const double Now = FPlatformTime::Seconds();
	if (Stock == 0)
	{
		Stock = 1;
		HeldSince = Now;
		Me.ServerPlace(&Me, FVector(Me.GetSide() == 1 ? -2500 : 2500, FMath::FRandRange(-300.0, 300.0), 1));
	}
	const double Turn = GetWorld()->GetTimeSeconds() * 0.7;
	// Keeps its sights on someone far away while walking in circles.
	if (!AimedAt.IsValid() || !AimedAt->GetMedical()->IsConscious() || FVector::Dist(AimedAt->GetActorLocation(), Me.GetActorLocation()) < 10000)
	{
		AimedAt = nullptr;
		double Farthest = 10000;
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			const double Distance = FVector::Dist(It->GetActorLocation(), Me.GetActorLocation());
			if (Distance > Farthest && It->GetMedical()->IsConscious())
			{
				Farthest = Distance;
				AimedAt = *It;
			}
		}
	}
	Me.GetController()->SetControlRotation(AimedAt.IsValid() ? (AimedAt->GetActorLocation() - Me.GetEyeLocation()).Rotation() : FRotator(0, FMath::RadiansToDegrees(Turn), 0));
	Me.AddMovementInput(FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0));
	++CrowdFrames;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == &Me)
		{
			continue;
		}
		const double Stamp = It->GetReplicatedServerLastTransformUpdateTimeStamp();
		FHeard& Last = Heard.FindOrAdd(*It);
		// Only while it moves: nothing is sent about a body that lies still.
		if (Stamp != Last.Stamp)
		{
			const double Distance = FVector::Dist(It->GetActorLocation(), Me.GetActorLocation());
			if (Last.Stamp > 0 && It->GetVelocity().SizeSquared2D() > 10000)
			{
				Gaps[AimedAt == *It ? 3 : Distance < 10000 ? 0 : Distance < 30000 ? 1 : 2].Add(Now - Last.At);
			}
			Last = { Stamp, Now };
		}
	}
	if (Now > HeldSince + 5)
	{
		FString Line;
		for (TArray<double>& List : Gaps)
		{
			List.Sort();
			Line += FString::Printf(TEXT(" %d/%.0f/%.0f"), List.Num(), List.IsEmpty() ? 0 : List[List.Num() / 2] * 1000, List.IsEmpty() ? 0 : List[List.Num() * 95 / 100] * 1000);
			List.Reset();
		}
		UE_LOG(LogFlatline, Log, TEXT("CROWD others=%d fps=%.0f ping=%.0f gaps n/median/p95 near, middle, far, aimed at%s"), Heard.Num(), CrowdFrames / (Now - HeldSince), Me.GetPlayerState()->GetPingInMilliseconds(), *Line);
		CrowdFrames = 0;
		HeldSince = Now;
	}
}

void UDevPilot::Items(AFlatlineCharacter& Me, AFlatlineCharacter& Body)
{
	UPackComponent& Pack = *Me.GetPack();
	UWeaponComponent& Gun = *Me.GetWeapon();
	AFlatlineHUD* Menu = CastChecked<AFlatlineHUD>(CastChecked<APlayerController>(Me.GetController())->GetHUD());
	ASupplyCabinet* Shop = nullptr;
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It) Shop = *It;
	if (!Shop)
	{
		return;
	}
	auto Snap = [](const TCHAR* Name) { if (FParse::Param(FCommandLine::Get(), TEXT("RoundShots"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Round") / Name, true, false); };
	auto Pull = [&] { Gun.SetTrigger(true); Gun.SetTrigger(false); };
	auto Find = [&](FName Item, int32 Rounds) { return Pack.GetItems().IndexOfByPredicate([&](const FPackItem& Entry) { return Entry.Item == Item && (Rounds < 0 || Entry.Rounds == Rounds); }); };
	auto Mags = [&] { int32 Sum = 0; for (const FPackItem& Entry : Pack.GetItems()) Sum += Entry.Item == TEXT("mag_rifle") ? Entry.Rounds : 0; return Sum; };
	auto Take = [&](FName Item) { for (AItemPickup* Pickup : Pack.GetReachablePickups()) if (Pickup->Stack.Item == Item) { Pack.PickUp(Pickup); return; } };
	auto Lies = [&](FName Item) { return Pack.GetReachablePickups().ContainsByPredicate([&](const AItemPickup* Pickup) { return Pickup->Stack.Item == Item; }); };
	const FVector Spot(-1250, 0, 1);
	const FPilotStep Steps[] = {
		{ 3, [&] { Me.ServerPlace(&Me, Spot); Me.ServerPlace(&Body, Spot + FVector(400, 0, 0)); }, nullptr, [&] { Check(TEXT("starts with rifle in hand and pistol, magazines in the pack"), Gun.GetGun().Item == TEXT("rifle") && Pack.GetGun(1).Item == TEXT("pistol") && Gun.GetGun().Rounds == 5 && Pack.Count(TEXT("mag_rifle")) == 4); } },
		{ 1.5, Pull, nullptr, nullptr },
		{ 1.5, Pull, nullptr, nullptr }, // works the bolt
		{ 1.5, Pull, nullptr, [&] { Check(TEXT("two shots, magazine down"), Gun.GetGun().Rounds == 4 && !Gun.GetGun().bChambered); Gun.Cycle(); } },
		{ 1.5, [&] { Gun.HoldReload(true); }, nullptr, [&] { Check(TEXT("a long hold shows the magazine and does not reload"), Gun.KnowsRounds() && !Gun.IsReloading() && Gun.GetGun().Rounds == 3); Snap(TEXT("items_check.png")); Gun.HoldReload(false); } },
		{ 0.1, [&] { Gun.HoldReload(true); }, nullptr, [&] { Gun.HoldReload(false); } },
		{ 5, nullptr, nullptr, [&] { Check(TEXT("a tap reloads the fullest magazine"), Gun.GetGun().Rounds == 6); Check(TEXT("the old one is in the pack with its rounds"), Pack.Count(TEXT("mag_rifle")) == 4 && Find(TEXT("mag_rifle"), 3) != INDEX_NONE); } },
		{ 1, [&] { Kept = Pack.Count(TEXT("pack_rifle")); Pack.ServerFill(Find(TEXT("mag_rifle"), 3), 1); Menu->OpenPack(); }, nullptr, [&] { Check(TEXT("filling takes time"), Pack.IsFilling() && Mags() < 24); Snap(TEXT("items_pack.png")); } },
		{ 3, nullptr, nullptr, [&] { Menu->Close(); Check(TEXT("magazine full again from the round pack"), Mags() == 24 && Pack.Count(TEXT("pack_rifle")) == Kept - 3 && !Pack.IsFilling()); Pack.ServerFill(Find(TEXT("mag_rifle"), 6), -1); } },
		{ 1.6, nullptr, nullptr, [&] { Check(TEXT("rounds come out loose"), Pack.Count(TEXT("rounds_rifle")) > 0); Pull(); } },
		{ 2, nullptr, nullptr, [&] { Kept = Pack.Count(TEXT("rounds_rifle")); Check(TEXT("shooting stops it"), !Pack.IsFilling() && Mags() + Kept == 24); Gun.Cycle(); } },
		{ 1.5, [&] { Kept = Gun.GetGun().Rounds; }, nullptr, [&] { Pack.Drop(FItemPlace::Long); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("rifle dropped, hands empty"), Pack.GetGun(0).Item.IsNone() && Gun.GetIndex() == INDEX_NONE && Lies(TEXT("rifle"))); Pull(); Take(TEXT("rifle")); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("picked up as it was"), Gun.GetGun().Item == TEXT("rifle") && Gun.GetGun().bMag && Gun.GetGun().Rounds == Kept && !Lies(TEXT("rifle"))); } },
		{ 1.5, [&] { Me.ServerPlace(&Me, Shop->GetActorLocation() * FVector(1, 1, 0) + FVector(130, 0, 1)); }, nullptr, [&] { Pack.ServerTakeSupply(TEXT("smg")); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("a second long gun goes into the pack"), Find(TEXT("smg"), -1) != INDEX_NONE && Pack.GetGun(0).Item == TEXT("rifle")); FItemPlace From, To; From.Index = Find(TEXT("smg"), -1); To.Index = FItemPlace::Sidearm; Pack.ServerTransfer(From, To); } },
		{ 1.5, [&] { Menu->OpenPack(); }, nullptr, [&] { Check(TEXT("a long gun does not fit the sidearm slot"), Find(TEXT("smg"), -1) != INDEX_NONE && Pack.GetGun(1).Item == TEXT("pistol")); FItemPlace From, To; From.Index = Find(TEXT("smg"), -1); To.Index = FItemPlace::Long; Pack.ServerTransfer(From, To); Snap(TEXT("items_shop.png")); } },
		{ 1.5, nullptr, nullptr, [&] { Menu->Close(); Check(TEXT("swapped with the one in the slot"), Pack.GetGun(0).Item == TEXT("smg") && (Find(TEXT("rifle"), -1) != INDEX_NONE || Lies(TEXT("rifle")))); } },
		{ 1.5, [&] { Pack.Drop(FItemPlace::Long); Me.ServerPlace(&Me, Spot); Me.ServerPlace(&Body, Spot + FVector(100, 0, 0)); }, nullptr, [&] { Kept = Pack.Count(TEXT("mag_rifle")); Pack.ServerSearch(&Body); Pack.TakeFrom(&Body, FItemPlace::Long); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("nobody conscious can be searched or robbed"), !Pack.GetSearched().Body && Pack.GetSearched().Items.IsEmpty() && Pack.GetGun(0).Item.IsNone()); Me.ServerHurt(&Body, 1, 0, EHurt::Arrest); } },
		{ 1.5, [&] { Me.GetController()->SetControlRotation(FRotator(-35, 0, 0)); }, nullptr, [&] { Menu->OpenPack(); Pack.ServerSearch(&Body); } }, // the screen asks for it too, but is not drawn without a GPU
		{ 2.5, nullptr, nullptr, [&] { Check(TEXT("an unconscious body shows its things"), Pack.GetSearched().Body == &Body && Pack.GetSearched().Items.Num() > 3 && Pack.GetSearched().Guns.Num() == 2 && Pack.GetSearched().Guns[0].Item == TEXT("rifle")); Snap(TEXT("items_search.png")); Pack.TakeFrom(&Body, FItemPlace::Long); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("its rifle is mine now"), Pack.GetGun(0).Item == TEXT("rifle") && Pack.GetSearched().Guns.Num() == 2 && Pack.GetSearched().Guns[0].Item.IsNone());
			const int32 Mag = Pack.GetSearched().Items.IndexOfByPredicate([](const FPackItem& Entry) { return Entry.Item == TEXT("mag_pistol"); }); Stock = Pack.Count(TEXT("mag_pistol")); if (Mag != INDEX_NONE) Pack.TakeFrom(&Body, Mag); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("and a magazine"), Pack.Count(TEXT("mag_pistol")) == Stock + 1); Menu->Close(); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("search ends with the menu"), !Pack.GetSearched().Body && Pack.GetSearched().Items.IsEmpty()); } },
	};
	RunSteps(Steps);
}

void UDevPilot::Stored(ABrainView& Brain)
{
	UOperatorComponent* Remote = UOperatorComponent::Of(Brain.GetPlayerState());
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Remote || Now < NextReport)
	{
		return;
	}
	NextReport = Now + 1;
	ADevice* Device = Remote->GetUsing();
	UE_LOG(LogFlatline, Log, TEXT("STORED place=%d using=%s view=%s rounds=%d"), static_cast<int32>(Brain.GetPlace()), Device ? *Device->Item.ToString() : TEXT("none"), *GetNameSafe(GetWorld()->GetFirstPlayerController()->GetViewTarget()), Device ? Device->Rounds : -1);
	Remote->SetTrigger(Device && Device->GetGun());
	if (!Device || !Device->GetGun())
	{
		Remote->ServerNext(); // also from the ground, where it must be refused
	}
}

void UDevPilot::Devices(AFlatlineCharacter& Me, AFlatlineCharacter& Body)
{
	UPackComponent& Pack = *Me.GetPack();
	UOperatorComponent& Remote = *UOperatorComponent::Of(Me.GetPlayerState());
	const APlayerController* Player = CastChecked<APlayerController>(Me.GetController());
	AFlatlineHUD* Menu = CastChecked<AFlatlineHUD>(Player->GetHUD());
	auto Snap = [](const TCHAR* Name) { if (FParse::Param(FCommandLine::Get(), TEXT("RoundShots"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Round") / Name, true, false); };
	ADevice* Turret = nullptr;
	ADevice* Lens = nullptr;
	for (TActorIterator<ADevice> It(GetWorld()); It; ++It) (It->GetGun() ? Turret : Lens) = *It;
	ASupplyCabinet* Shop = nullptr;
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It) Shop = *It;
	ABrainStorage* Storage = nullptr;
	for (TActorIterator<ABrainStorage> It(GetWorld()); It; ++It) Storage = *It;
	if (!Shop || !Storage)
	{
		return;
	}
	auto Find = [&](FName Item) { return Pack.GetItems().IndexOfByPredicate([&](const FPackItem& Entry) { return Entry.Item == Item; }); };
	auto Face = [&](double Yaw) { Me.GetController()->SetControlRotation(FRotator(0, Yaw, 0)); };
	const FVector Spot(-1000, 0, 1);
	const FPilotStep Steps[] = {
		{ 3, [&] { Me.ServerPlace(&Me, Shop->GetActorLocation() * FVector(1, 1, 0) + FVector(130, 0, 1)); Me.ServerPlace(&Body, Spot + FVector(700, 0, 0)); Face(0); }, nullptr, [&] { for (const TCHAR* Item : { TEXT("turret"), TEXT("camera"), TEXT("mag_mg") }) Pack.ServerTakeSupply(Item); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("turret, camera and magazine are items"), Find(TEXT("turret")) != INDEX_NONE && Find(TEXT("camera")) != INDEX_NONE && Find(TEXT("mag_mg")) != INDEX_NONE); Me.ServerPlace(&Me, Spot); Menu->OpenPack(); } },
		{ 1.5, nullptr, nullptr, [&] { Snap(TEXT("devices_pack.png")); Pack.ServerDeploy(Find(TEXT("turret"))); } },
		{ 1.5, [&] { Menu->Close(); }, nullptr, [&] { Check(TEXT("setting up takes time"), !Turret && Pack.GetWorkLeft() > 0); Snap(TEXT("devices_setup.png")); } },
		{ 4, nullptr, nullptr, [&] { Check(TEXT("turret stands, out of the pack"), Turret && Find(TEXT("turret")) == INDEX_NONE && Turret->Rounds == 0 && !Turret->bManned); if (Turret) Remote.ServerUse(Turret); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("controlled from beside it, seeing through it"), Turret && Remote.GetUsing() == Turret && Turret->bManned && Player->GetViewTarget() == Turret); Remote.SetTrigger(true); } },
		{ 1.5, nullptr, nullptr, [&] { Remote.SetTrigger(false); Check(TEXT("empty, it does not fire"), Turret && Turret->Rounds == 0 && Body.GetMedical()->GetVisible().Bleeding == 0); if (Turret) Pack.ServerLoad(Turret); } },
		{ 5, nullptr, nullptr, [&] { Check(TEXT("loaded by hand"), Turret && Turret->Rounds == 36 && Find(TEXT("mag_mg")) == INDEX_NONE); Remote.AimAt(Body.GetActorLocation()); } },
		{ 1.2, [&] { Snap(TEXT("devices_turret.png")); Remote.SetTrigger(true); }, [&] { Remote.AimAt(Body.GetActorLocation()); }, [&] { Remote.SetTrigger(false); } },
		{ 1, nullptr, nullptr, [&] { Check(TEXT("it hits like any gun"), Turret && Turret->Rounds < 36 && Turret->Rounds > 20 && Body.GetMedical()->GetVisible().Bleeding != 0); Kept = Turret ? Turret->Rounds : 0; Remote.Leave(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("left alone it is silent"), Turret && !Turret->bManned && !Remote.GetUsing() && Player->GetViewTarget() == &Me && Turret->Rounds == Kept); Me.ServerPlace(&Me, Spot - FVector(0, 600, 0)); } },
		{ 1.5, [&] { Face(90); }, nullptr, [&] { if (Turret) Remote.ServerUse(Turret); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("not from a distance while awake"), !Remote.GetUsing()); Pack.ServerDeploy(Find(TEXT("camera"))); } },
		{ 3.5, nullptr, nullptr, [&] { Check(TEXT("camera set up"), Lens != nullptr); Me.ServerHurt(&Me, 1, 0, EHurt::Arrest); } },
		{ 2, nullptr, nullptr, [&] { Remote.ServerNext(); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("unconscious: the first device"), Remote.GetUsing() && !Me.GetMedical()->IsConscious()); Fresh = Remote.GetUsing() && Remote.GetUsing()->GetGun(); Snap(TEXT("devices_down1.png")); Remote.ServerNext(); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("then the other one"), Remote.GetUsing() && (Remote.GetUsing()->GetGun() != nullptr) != (Fresh > 0)); Snap(TEXT("devices_down2.png")); Remote.ServerNext(); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("then back to the own view"), !Remote.GetUsing() && Player->GetViewTarget() == &Me); Remote.ServerNext(); } },
		{ 1.5, nullptr, nullptr, [&] { if (!Remote.GetUsing() || !Remote.GetUsing()->GetGun()) Remote.ServerNext(); } },
		{ 1.5, nullptr, nullptr, [&] { Remote.SetTrigger(true); } },
		{ 1, nullptr, nullptr, [&] { Remote.SetTrigger(false); } },
		{ 1, nullptr, nullptr, [&] { Check(TEXT("fired by an unconscious soldier"), Turret && Turret->Rounds < Kept && Turret->bManned); Me.ServerResetRange(); } },
		{ 2.5, nullptr, nullptr, [&] { Check(TEXT("waking up ends it"), Me.GetMedical()->IsConscious() && !Remote.GetUsing() && Player->GetViewTarget() == &Me && Turret && !Turret->bManned); Me.ServerPlace(&Body, Spot + FVector(700, 0, 0)); } },
		{ 1.5, [&] { Me.ServerPlace(&Me, Spot + FVector(600, 0, 0)); }, nullptr, [&] { Me.ServerHurt(&Body, 0, 0, EHurt::Extract); Kept = Turret ? Turret->Rounds : 0; } },
		{ 4, nullptr, nullptr, [&] { Check(TEXT("a brain on the ground controls nothing"), Turret && !Turret->bManned && Turret->Rounds == Kept); for (AItemPickup* Pickup : Pack.GetReachablePickups()) if (Pickup->Stack.Item == TEXT("brain")) Pack.PickUp(Pickup); } },
		{ 1.5, nullptr, nullptr, [&] { Me.ServerPlace(&Me, Storage->GetActorLocation() * FVector(1, 1, 0) + FVector(110, 0, 1)); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("brain picked up"), Pack.Count(TEXT("brain")) == 1); Pack.ServerStoreBrains(); } },
		{ 6, nullptr, nullptr, [&] { Check(TEXT("a stored brain fires it"), Turret && Turret->bManned && Turret->Rounds < Kept); Me.ServerPlace(&Me, Spot - FVector(400, 0, 0)); Pack.ServerGive(TEXT("mg")); } },
		{ 1, nullptr, [&] { if (Turret) Me.GetController()->SetControlRotation((Turret->GetEye() - FVector(0, 0, 40) - Me.GetEyeLocation()).Rotation()); }, [&] { Check(TEXT("whole before"), Turret && Turret->GetHealthPercent() == 100); Me.GetWeapon()->SetTrigger(true); } },
		{ 5, nullptr, [&] { if (Turret) Me.GetController()->SetControlRotation((Turret->GetEye() - FVector(0, 0, 40) - Me.GetEyeLocation()).Rotation()); else Me.GetWeapon()->SetTrigger(false); }, [&] { Me.GetWeapon()->SetTrigger(false); Check(TEXT("shot to pieces"), !Turret); Me.ServerPlace(&Me, Spot - FVector(0, 600, 0)); } },
		{ 1.5, nullptr, nullptr, [&] { if (Lens) Pack.ServerPackUp(Lens); Kept = Pack.Count(TEXT("camera")); } },
		{ 3.5, nullptr, nullptr, [&] { Check(TEXT("camera packed away again"), !Lens && Pack.Count(TEXT("camera")) == Kept + 1); } },
	};
	RunSteps(Steps);
}

void UDevPilot::Leader(AFlatlineCharacter& Me)
{
	using namespace Flatline::Medical;
	const TArray<Flatline::Content::FRoleSpec>& Roles = Flatline::Content::GetMedicalTables()->Roles;
	const int32 Lead = Roles.IndexOfByPredicate([](const auto& Role) { return Role.bMap; });
	AFlatlineHUD* Menu = CastChecked<AFlatlineHUD>(CastChecked<APlayerController>(Me.GetController())->GetHUD());
	auto Snap = [](const TCHAR* Name) { if (FParse::Param(FCommandLine::Get(), TEXT("RoundShots"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Round") / Name, true, false); };
	int32 Enemies = 0;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const AFlatlinePlayerState* Theirs = Cast<AFlatlinePlayerState>(It->GetPlayerState());
		if (*It != &Me && !Donor.IsValid() && Theirs && Theirs->Side == Me.GetSide() && Theirs->bJobChosen) Donor = *It;
		Enemies += Theirs && Theirs->Side && Theirs->Side != Me.GetSide() && It->GetMedical()->IsConscious() && It->GetWeapon()->GetIndex() != INDEX_NONE;
	}
	AFlatlineCharacter* Mate = Donor.Get();
	const AFlatlinePlayerState* MateState = Mate ? Cast<AFlatlinePlayerState>(Mate->GetPlayerState()) : nullptr;
	auto Back = [&] { return Mate && !Mate->IsAbsent() && MateState && MateState->Job == 2; };
	auto Gone = [&] { return Mate && Mate->IsAbsent() && !MateState; };
	const uint8 Arm = static_cast<uint8>(ERegion::ArmL);

	// Each step waits for something the other games do.
	struct FWait { const TCHAR* Name; TFunction<bool()> Until; TFunction<void()> Then; double Settle = 0; };
	const FWait Steps[] = {
		{ TEXT("own body"), [&] { return Me.GetSide() != 0 && Me.CanChooseRole(); }, [&] { Me.GetPack()->ServerChooseRole(Lead); }, 2 },
		{ TEXT("squad mate joins"), Back, [&] { Me.ServerPlace(Mate, Me.GetPose().Feet + FVector(250, 0, 1)); Me.GetController()->SetControlRotation(FRotator(-10, 0, 0)); Menu->MapButton(); }, 3 },
		{ TEXT("map opens"), [&] { return Menu->IsMenuOpen(); }, [&] { Snap(TEXT("map.png")); }, 3 },
		{ TEXT("mate disconnects, body stays"), Gone, [&] { Check(TEXT("still conscious, named"), Mate->GetMedical()->IsConscious() && !Mate->GetAbsentName().IsEmpty() && Mate->GetAbsentSquad() == 1); Snap(TEXT("map_absent.png")); Me.ServerHurt(Mate, Arm, 25, 0); }, 3 },
		{ TEXT("can be hurt"), [&] { return Mate && Mate->GetMedical()->GetVisible().Bleeding != 0; }, [&] { Menu->Close(); }, 2 },
		{ TEXT("seen from the front"), [&] { return !Menu->IsMenuOpen(); }, [&] { Snap(TEXT("absent.png")); UE_LOG(LogFlatline, Log, TEXT("MEDIC want back")); }, 2 },
		{ TEXT("back in the same body, same role, still wounded"), [&] { return Back() && Mate->GetMedical()->GetVisible().Bleeding != 0; }, [&] { Before = MateState; UE_LOG(LogFlatline, Log, TEXT("MEDIC want crash")); }, 8 },
		{ TEXT("back again before the server noticed"), [&] { return Back() && MateState != Before.Get(); }, [&] { UE_LOG(LogFlatline, Log, TEXT("MEDIC want gone")); }, 0 },
		{ TEXT("disconnects a third time"), Gone, [&] { Me.ServerHurt(Mate, 0, 0, EHurt::Extract); }, 3 },
		{ TEXT("brain out: the empty body is nobody's"), [&] { return Mate && !Mate->IsAbsent() && !Mate->GetMedical()->IsConscious(); }, [&] { Enemies0 = Enemies; UE_LOG(LogFlatline, Log, TEXT("MEDIC want brain")); }, 2 },
		{ TEXT("newcomer walks out of the body machine, armed"), [&] { return Enemies > Enemies0; }, nullptr, 0 },
	};
	const double Now = GetWorld()->GetTimeSeconds();
	if (TourStep >= UE_ARRAY_COUNT(Steps))
	{
		if (TourStep++ == UE_ARRAY_COUNT(Steps)) UE_LOG(LogFlatline, Log, TEXT("MEDIC done failures=%d"), Failures);
		return;
	}
	const FWait& Step = Steps[TourStep];
	if (!bEntered)
	{
		bEntered = true;
		StepStart = Now;
	}
	if (Now < StepStart + Step.Settle)
	{
		return;
	}
	const bool bThere = Step.Until();
	if (bThere || Now > StepStart + 200)
	{
		Check(Step.Name, bThere);
		if (Step.Then && (Mate || TourStep == 0)) Step.Then();
		++TourStep;
		bEntered = false;
	}
}

void UDevPilot::Slots(AFlatlineCharacter& Me)
{
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	const AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Me.GetPlayerState());
	const int32 Buyer = Tables.Roles.IndexOfByPredicate([](const auto& Role) { return Role.bSpends; });
	if (!Donor.IsValid())
	{
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			const AFlatlinePlayerState* Theirs = Cast<AFlatlinePlayerState>(It->GetPlayerState());
			if (*It != &Me && Theirs && Theirs->Side == Me.GetSide() && Theirs->bJobChosen) Donor = *It;
		}
	}
	ASupplyCabinet* Shop = nullptr;
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It) Shop = It->Side && It->Side == Me.GetSide() ? *It : Shop;
	if (!Donor.IsValid() || !Shop || !Mine)
	{
		return;
	}
	AFlatlineCharacter& Mate = *Donor;
	UPackComponent& Pack = *Me.GetPack();
	const FVector Spot = Shop->GetActorLocation() * FVector(1, 1, 0) + FVector(Shop->GetActorLocation().X > 0 ? -140 : 140, 0, 1);
	auto Buy = [&] { Stock = Mine->Pool; Pack.ServerTakeSupply(TEXT("dressing")); };
	auto Bought = [&] { return Mine->Pool < Stock; };
	auto Stir = [&] { Me.GetController()->SetControlRotation(FRotator(0, GetWorld()->GetTimeSeconds() * 30, 0)); };
	const FPilotStep Steps[] = {
		{ 3, nullptr, nullptr, [&] { const AFlatlinePlayerState* Other = Cast<AFlatlinePlayerState>(Mate.GetPlayerState());
			Check(TEXT("same squad as the first player on the side"), Mine->Squad == 1 && Other && Other->Squad == 1);
			Check(TEXT("the quartermaster slot shows as full, others open"), !(Mine->RolesOpen & (1 << Buyer)) && (Mine->RolesOpen & 1)); Pack.ServerChooseRole(Buyer); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("a second quartermaster is refused"), Pack.GetRole() != Buyer && Me.CanChooseRole()); Pack.ServerChooseRole(2); Me.ServerPlace(&Me, Spot); Me.ServerPlace(&Mate, Spot - FVector(0, 90 * FMath::Sign(Spot.Y), 0)); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("an open role can be taken"), Pack.GetRole() == 2); Pack.ServerStandIn(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("no standing in while the quartermaster is up"), !Mine->bActing && !Mine->bCanStandIn); Buy(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("a doctor cannot spend points"), !Bought()); Me.ServerHurt(&Mate, 1, 0, EHurt::Arrest); } },
		{ 3, nullptr, nullptr, [&] { Check(TEXT("quartermaster unconscious: standing in is offered"), Mine->bCanStandIn); Pack.ServerStandIn(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("stands in"), Mine->bActing); Buy(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("and can spend points"), Bought()); Me.GetCare()->ServerStart(&Mate, static_cast<uint8>(Flatline::Content::ECareAction::Defib), 0, NAME_None); } },
		{ 9, nullptr, nullptr, [&] { Check(TEXT("over once the quartermaster is revived"), Mate.GetMedical()->IsConscious() && !Mine->bActing && !Mine->bCanStandIn); Buy(); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("and no more spending"), !Bought()); } },
		{ Tables.IdleSeconds - 30, nullptr, Stir, [&] { Check(TEXT("a short rest is not idling"), !Mine->bCanStandIn); } },
		{ 32, nullptr, Stir, [&] { Check(TEXT("quartermaster inactive: standing in is offered"), Mine->bCanStandIn); Pack.ServerStandIn(); } },
		{ 3, nullptr, Stir, [&] { Check(TEXT("stands in again"), Mine->bActing); } },
		{ 8, nullptr, Stir, [&] { Check(TEXT("over once the quartermaster moves"), !Mine->bActing && !Mine->bCanStandIn); Me.ServerHurt(&Mate, static_cast<uint8>(Flatline::Medical::ERegion::Head), 0, EHurt::Extract); } },
		{ 4, nullptr, Stir, [&] { Check(TEXT("quartermaster's brain out: standing in is offered"), Mine->bCanStandIn); } },
	};
	RunSteps(Steps);
}

void UDevPilot::Attack(AFlatlineCharacter& Me)
{
	const AFlatlineGameState* State = GetWorld()->GetGameState<AFlatlineGameState>();
	const uint8 Side = Me.GetSide();
	const ABaseZone* Home = Side ? ABaseZone::Find(*GetWorld(), Side) : nullptr;
	const ABaseZone* Goal = Side ? ABaseZone::Find(*GetWorld(), 3 - Side) : nullptr;
	if (!State || !Home || !Goal)
	{
		return;
	}
	const int32 Theirs = 2 - Side;
	auto ToGoal = [&](double Within) { const FVector To = Goal->GetActorLocation() - Me.GetActorLocation(); if (To.Size2D() > Within) Me.AddMovementInput((FMath::Abs(Me.GetActorLocation().Y) > 60 && To.Size2D() > 2500 ? FVector(To.X, -Me.GetActorLocation().Y * 20, 0) : To).GetSafeNormal2D()); };
	const AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Me.GetPlayerState());
	AResourcePoint* Near = nullptr;
	for (TActorIterator<AResourcePoint> It(GetWorld()); It; ++It)
	{
		Near = !Near || FVector::Dist2D(It->GetActorLocation(), Home->GetActorLocation()) < FVector::Dist2D(Near->GetActorLocation(), Home->GetActorLocation()) ? *It : Near;
	}
	if (!Mine || !Near)
	{
		return;
	}
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	UPackComponent& Pack = *Me.GetPack();
	const int32 Buyer = Tables.Roles.IndexOfByPredicate([](const auto& Role) { return Role.bSpends; });
	ASupplyCabinet* Shop = nullptr;
	AMachine* Printer = nullptr;
	AMachine* Grower = nullptr;
	for (TActorIterator<ASupplyCabinet> It(GetWorld()); It; ++It) Shop = It->Side == Side ? *It : Shop;
	for (TActorIterator<AMachine> It(GetWorld()); It; ++It)
	{
		if (It->Side == Side) (It->Kind == EMachine::Printer ? Printer : Grower) = *It;
	}
	if (!Shop || !Printer || !Grower)
	{
		return;
	}
	auto Snap = [&](const TCHAR* Name)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("RoundShots")))
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Round") / Name, true, false);
		}
	};
	AFlatlineHUD* Menu = CastChecked<AFlatlineHUD>(CastChecked<APlayerController>(Me.GetController())->GetHUD());
	auto Beside = [&](const AActor* Machine) { Me.ServerPlace(&Me, Machine->GetActorLocation() + FVector(Home->GetActorLocation().X > Machine->GetActorLocation().X ? 140 : -140, 0, 1)); };
	const double Ahead = Goal->GetActorLocation().X > 0 ? 1 : -1;
	const FPilotStep Steps[] = {
		{ 3, nullptr, nullptr, [&] { Check(TEXT("starts at its own base, round running"), Home->GetActorLocation().X * Me.GetActorLocation().X > 0 && FVector::Dist2D(Home->GetActorLocation(), Me.GetActorLocation()) < 2500 && State->bRound && State->bBegan && !State->Winner);
			Check(TEXT("the other player is seen on the other side, a kilometre off"), Partner.IsValid() && Partner->GetSide() == 3 - Side && FVector::Dist2D(Partner->GetActorLocation(), Me.GetActorLocation()) > 90000); Check(TEXT("roles can be chosen here"), Me.CanChooseRole());
			Check(TEXT("own pool known, the enemy's not"), Mine->Pool >= Tables.StartPoints && Mine->IncomePerMin == Tables.BaseIncomePerMin && Partner.IsValid() && Partner->GetPlayerState<AFlatlinePlayerState>()->Pool == 0); } },
		{ 1.5, [&] { Beside(Shop); }, nullptr, [&] { Pack.ServerTakeSupply(TEXT("dressing")); } },
		{ 1.5, [&] { MarkYaw = Mine->Pool; Menu->OpenPack(); }, nullptr, [&] { Snap(TEXT("shop_rifleman.png")); Check(TEXT("a rifleman cannot spend points"), Pack.Count(TEXT("dressing")) == 4 && Mine->Pool >= Tables.StartPoints); Pack.ServerChooseRole(Buyer); } },
		{ 1.5, nullptr, nullptr, [&] { Check(TEXT("quartermaster chosen, and only once"), Pack.GetRole() == Buyer && !Me.CanChooseRole()); MarkYaw = Mine->Pool; Pack.ServerTakeSupply(TEXT("dressing")); } },
		{ 1.5, nullptr, nullptr, [&] { Snap(TEXT("shop_buyer.png")); Check(TEXT("bought supplies from the pool"), Pack.Count(TEXT("dressing")) == 8 && FMath::Abs(MarkYaw - Tables.Prices[TEXT("dressing")] - Mine->Pool) <= 1); } },
		{ 1.5, [&] { Beside(Printer); }, nullptr, [&] { Snap(TEXT("printer.png")); MarkYaw = Mine->Pool; Pack.ServerOrder(Printer, TEXT("lung")); } },
		{ 1.5, nullptr, nullptr, [&] { Snap(TEXT("printing.png")); Check(TEXT("printing a lung, paid for"), Printer->IsBusy() && FMath::Abs(MarkYaw - Tables.Printed[TEXT("lung")] - Mine->Pool) <= 1); Beside(Grower); } },
		{ 1.5, nullptr, nullptr, [&] { MarkYaw = Mine->Pool; Pack.ServerOrder(Grower, TEXT("body")); } },
		{ 1.5, nullptr, nullptr, [&] { Snap(TEXT("bodies.png")); Menu->Close(); Check(TEXT("a body costs more than is left"), !Grower->IsBusy() && Mine->Pool >= MarkYaw); } },
		{ 5, [&] { Me.ServerPlace(&Me, Near->GetActorLocation()); }, nullptr, [&] { Check(TEXT("taking a resource point"), Near->Taker == Side && Near->Held > 0 && Near->Side == 0); } },
		{ Tables.PointSeconds, nullptr, nullptr, [&] { Check(TEXT("point taken, income up"), Near->Side == Side && Mine->IncomePerMin == Tables.BaseIncomePerMin + Tables.PointIncomePerMin); } },
		{ 2, [&] { Beside(Printer); }, nullptr, [&] { Check(TEXT("the lung is ready"), !Printer->IsBusy() && Pack.GetReachablePickups().ContainsByPredicate([](const AItemPickup* Pickup) { return Pickup->Stack.Item == TEXT("lung"); })); } },
		{ 12, [&] { Me.ServerPlace(&Me, Goal->GetActorLocation() - FVector(Ahead * 2500, 0, 0)); MarkYaw = Mine->Pool; }, [&] { if (GetWorld()->GetTimeSeconds() - StepStart > 1) ToGoal(100); }, [&] { Check(TEXT("the point pays after leaving it"), Near->Side == Side && Mine->Pool >= MarkYaw + 4);
			Check(TEXT("reached the enemy base, clock counting"), Goal->Contains(Me.GetPose().Feet) && State->Held[Theirs] > 0); Check(TEXT("no role change at the enemy base"), !Me.CanChooseRole()); } },
		{ 11, nullptr, [&] { if (State->Contested[Theirs] && Stock == 0) Stock = State->Held[Theirs]; }, [&] { Check(TEXT("a defender in the zone stops the clock"), State->Contested[Theirs] && Stock > 0 && State->Held[Theirs] == Stock); } },
		{ 68, nullptr, nullptr, [&] { Check(TEXT("base taken wins the round"), State->Winner == Side && State->Why == ERoundEnd::BaseTaken && State->RestartIn > 0); } },
	};
	const FPilotStep After[] = {
		{ 3, nullptr, nullptr, [&] { Check(TEXT("new round, back at the own base"), !State->Winner && State->Held[Theirs] == 0 && FVector::Dist2D(Home->GetActorLocation(), Me.GetActorLocation()) < 2500 && Me.GetMedical()->IsConscious());
			Check(TEXT("points, pool and roles start again"), Me.CanChooseRole() && Pack.GetRole() == 0 && Near->Side == 0 && Mine->Pool < Tables.StartPoints + 5); } },
		{ 2.5, [&] { Me.ServerPlace(&Me, FVector(-25000 * Ahead, 0, 1)); if (Partner.IsValid()) Me.ServerPlace(Partner.Get(), FVector(25000 * Ahead, 0, 1)); Pack.ServerGive(TEXT("rifle")); }, nullptr, nullptr },
		{ 2, [&] { if (Partner.IsValid()) { Me.GetController()->SetControlRotation((Flatline::Ballistics::Lead(Me.GetEyeLocation(), Partner->GetPose().Feet + FVector(0, 0, 130), FVector::ZeroVector, Me.GetWeapon()->GetSpec().SpeedCm) - Me.GetEyeLocation()).Rotation()); Me.GetWeapon()->SetTrigger(true); Me.GetWeapon()->SetTrigger(false); } }, nullptr, [&] { Check(TEXT("a rifle hits at 500 m"), Partner.IsValid() && Partner->GetMedical()->GetVisible().Bleeding != 0); } },
		{ 2, [&] { if (Partner.IsValid()) Me.ServerHurt(Partner.Get(), 1, 0, EHurt::Arrest); }, nullptr, [&] { Check(TEXT("nobody left conscious loses"), State->Winner == Side && State->Why == ERoundEnd::Collapse); } },
	};
	if (!bSecondRound)
	{
		if (TourStep < UE_ARRAY_COUNT(Steps))
		{
			RunSteps(Steps);
		}
		else if (!State->Winner)
		{
			bSecondRound = true;
			TourStep = 0;
			bEntered = false;
		}
	}
	else
	{
		RunSteps(After);
	}
}

void UDevPilot::Medic(AFlatlineCharacter& Me, AFlatlineCharacter& Patient)
{
	using namespace Flatline::Medical;
	using EAction = Flatline::Content::ECareAction;
	const double Now = GetWorld()->GetTimeSeconds();
	UCareComponent& Care = *Me.GetCare();
	UPackComponent& Pack = *Me.GetPack();
	const FExamReport& Exam = Care.GetExam();
	const uint8 LegL = static_cast<uint8>(ERegion::LegL);
	const uint8 Chest = static_cast<uint8>(ERegion::Chest);
	const uint8 ArmR = static_cast<uint8>(ERegion::ArmR);
	const uint8 LegBit = 1 << LegL;
	auto Do = [&](EAction Action, uint8 Arg = 0, FName Item = NAME_None) { Care.ServerStart(&Patient, static_cast<uint8>(Action), Arg, Item); };
	auto Walk = [&](double X, double Y) { Me.AddMovementInput(FVector(X, Y, 0)); };
	auto Dressed = [&](int32 i) { return Exam.Wounds.IsValidIndex(i) && Exam.Wounds[i].bDressed; };

	const FPilotStep Steps[] = {
		{ 2, [&] { Pack.ServerChooseRole(1); }, [&] { if (FVector::Dist2D(Me.GetActorLocation(), Patient.GetActorLocation()) > 120) Me.AddMovementInput((Patient.GetActorLocation() - Me.GetActorLocation()).GetSafeNormal2D()); },
			[&] { Check(TEXT("walked into reach as corpsman"), Care.CanReach(&Patient) && Pack.GetTier() == 2 && Pack.Count(TEXT("dressing")) == 12); } },
		{ 1.5, [&] { Me.ServerHurt(&Patient, LegL, 16, EHurt::Bone); Me.ServerHurt(&Patient, LegL, 16, EHurt::Bone); Me.ServerHurt(&Patient, Chest, 45, 0); Care.ServerExamine(&Patient); }, nullptr,
			[&] { Check(TEXT("exam shows three wounds and the broken leg"), Exam.Patient == &Patient && Exam.Wounds.Num() == 3 && Exam.Wounds[2].bDeep && Exam.Fractured == LegBit);
				Check(TEXT("exam hides pulse and scanner values"), Exam.Pulse == 0 && !Exam.bScanned && Exam.BloodMl == 0 && Exam.BloodType.IsNone()); } },
		{ 1, [&] { Do(EAction::Dress, 2); }, nullptr, [&] { Check(TEXT("deep wound must be packed first"), !Care.IsBusy() && Care.GetNote().Contains(TEXT("Pack"))); } },
		{ 0.8, [&] { Do(EAction::Pack, 2); }, nullptr, [&] { Check(TEXT("packing takes time and shows progress"), Care.IsBusy() && Care.GetProgress() > 0 && !Exam.Wounds[2].bPacked); } },
		{ 2, nullptr, nullptr, [&] { Check(TEXT("packed"), Exam.Wounds[2].bPacked && Pack.Count(TEXT("packing")) == 8); } },
		{ 2.8, [&] { Do(EAction::Dress, 2); }, nullptr, [&] { Check(TEXT("dressed, one dressing used"), Dressed(2) && Pack.Count(TEXT("dressing")) == 11); } },
		{ 1.5, [&] { Do(EAction::Dress, 0); }, [&] { if (Now - StepStart > 0.6) Walk(-1, 0); }, [&] { Check(TEXT("walking off interrupts, nothing used"), !Care.IsBusy() && !Dressed(0) && Pack.Count(TEXT("dressing")) == 11); } },
		{ 1.5, nullptr, [&] { if (FVector::Dist2D(Me.GetActorLocation(), Patient.GetActorLocation()) > 120) Me.AddMovementInput((Patient.GetActorLocation() - Me.GetActorLocation()).GetSafeNormal2D()); }, [&] { Care.ServerExamine(&Patient); } },
		{ 1.8, [&] { Do(EAction::Tourniquet, LegL); }, nullptr, [&] { Check(TEXT("tourniquet on"), Exam.Tourniquet == LegBit); } },
		{ 3.8, [&] { Do(EAction::Splint, LegL); }, nullptr, [&] { Check(TEXT("splinted, still broken"), Exam.Splinted == LegBit && Exam.Fractured == LegBit); } },
		{ 2.8, [&] { Do(EAction::Dress, 0); }, nullptr, nullptr },
		{ 2.8, [&] { Do(EAction::Dress, 1); }, nullptr, [&] { Check(TEXT("all wounds dressed"), Dressed(0) && Dressed(1)); } },
		{ 1.8, [&] { Do(EAction::Release, LegL); }, nullptr, [&] { Check(TEXT("tourniquet off"), Exam.Tourniquet == 0); } },
		{ 15, [&] { Do(EAction::SetFracture, LegL); }, nullptr, [&] { Check(TEXT("bone set"), Exam.Fractured == 0); } },
		{ 1.8, [&] { Do(EAction::Scan); }, nullptr, [&] { Check(TEXT("scan reveals blood, type and no active bleeding"), Exam.bScanned && Exam.BloodMl > 0 && Exam.BloodMl < 5000 && !Exam.BloodType.IsNone() && Exam.BleedMlMin == 0); } },
		{ 1, [&] { Me.ServerHurt(&Patient, ArmR, 12, EHurt::Artery); }, nullptr, [&] { Check(TEXT("an arterial bleed is visible and deep"), Exam.Wounds.Num() == 4 && Exam.Wounds[3].bArterial && Exam.Wounds[3].bDeep && Patient.GetMedical()->GetVisible().Arterial == 1 << ArmR); } },
		{ 1.8, [&] { Do(EAction::Tourniquet, ArmR); }, nullptr, [&] { Check(TEXT("a tourniquet stops it"), Exam.Tourniquet == 1 << ArmR && Patient.GetMedical()->GetVisible().Arterial == 0); } },
		{ 1, [&] { Do(EAction::Dress, 3); }, nullptr, [&] { Check(TEXT("an artery cannot simply be dressed"), !Care.IsBusy() && Care.GetNote().Contains(TEXT("suturing"))); } },
		{ 8.8, [&] { Do(EAction::Suture, 3); }, nullptr, [&] { Check(TEXT("sutured, one kit use spent"), Dressed(3) && Pack.Count(TEXT("suture")) == 5); } },
		{ 1.8, [&] { Do(EAction::Release, ArmR); }, nullptr, [&] { Check(TEXT("and it holds with the tourniquet off"), Exam.Tourniquet == 0 && Patient.GetMedical()->GetVisible().Bleeding == 0); } },
		{ 1, [&] { Me.ServerHurt(&Patient, Chest, 0, EHurt::Arrest); Care.ServerExamine(&Patient); }, nullptr, [&] { Check(TEXT("arrest looks like unconsciousness until checked"), !Exam.bResponsive && Exam.Pulse == 0); } },
		{ 2.3, [&] { Do(EAction::Check); }, nullptr, [&] { Check(TEXT("hands-on check finds no pulse"), Exam.Pulse == 2); } },
		{ 4.8, [&] { Do(EAction::Cpr); }, nullptr, [&] { Check(TEXT("CPR bought time"), Care.GetNote().Contains(TEXT("bought more time"))); } },
		{ 1.8, [&] { Do(EAction::Scan); }, nullptr, [&] { Check(TEXT("window above the normal 15 minutes"), Exam.WindowSec > 900); } },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("defib restores the pulse and spends a charge"), Exam.bResponsive && Exam.Pulse == 1 && Pack.Count(TEXT("defib")) == 5); } },
		{ 4.8, [&] { Do(EAction::Transfuse, 0, TEXT("blood_o_neg")); }, nullptr, [&] { Check(TEXT("transfusion used one bag"), Pack.Count(TEXT("blood_o_neg")) == 1); } },
		{ 1.2, [&] { Me.GetHaul()->ServerHaul(&Patient, EHaul::Carry); }, nullptr, [&] { Check(TEXT("a conscious soldier can be carried"), Patient.GetMedical()->IsConscious() && Me.GetHaul()->GetLoad() == &Patient); } },
		{ 2.5, nullptr, nullptr, [&] { Check(TEXT("and gets free by acting"), !Me.GetHaul()->IsHauling() && !Patient.GetHaul()->GetBearer() && Patient.GetPose().Feet.Z < 10); } },
		{ 1, [&] { Me.ServerHurt(&Patient, Chest, 0, EHurt::Arrest); }, nullptr, nullptr },
		{ 5, [&] { MarkYaw = Patient.GetActorRotation().Yaw; }, nullptr, [&] { Check(TEXT("looking around does not turn the body"), !Patient.GetMedical()->IsConscious() && FMath::Abs(FRotator::NormalizeAxis(Patient.GetActorRotation().Yaw - MarkYaw)) < 1); } },
		// Away from the operating theatre behind the start: letting go beside the table lays the patient on it.
		{ 1, [&] { Me.GetHaul()->ServerHaul(&Patient, EHaul::Drag); Mark = Patient.GetActorLocation(); }, nullptr, [&] { Check(TEXT("dragging"), Me.GetHaul()->GetLoad() == &Patient); } },
		{ 2.5, nullptr, [&] { Walk(1, 0); }, [&] { const double Speed = Me.GetVelocity().Size2D(); Check(TEXT("drag speed is 52% of a walk"), FMath::IsNearlyEqual(Speed, 229, 8));
				Check(TEXT("the body followed"), FVector::Dist2D(Patient.GetActorLocation(), Mark) > 300 && FVector::Dist2D(Patient.GetActorLocation(), Me.GetActorLocation()) < 180); } },
		{ 1, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Drag); }, nullptr, [&] { Check(TEXT("let go"), !Me.GetHaul()->IsHauling() && !Patient.GetHaul()->GetBearer()); } },
		{ 1, [&] { Me.GetHaul()->ServerHaul(&Patient, EHaul::Carry); Mark = Patient.GetActorLocation(); }, nullptr, [&] { Check(TEXT("carrying, no weapon in hand"), Me.GetHaul()->GetMode() == EHaul::Carry && !Me.GetWeapon()->HandsFree()); } },
		{ 1.5, nullptr, [&] { Walk(-1, 0); }, [&] { Check(TEXT("carry is faster than drag"), FMath::IsNearlyEqual(Me.GetVelocity().Size2D(), 317, 8)); Check(TEXT("carried body is off the ground"), Patient.GetPose().Feet.Z > 70); } },
		{ 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); }, nullptr, [&] { Check(TEXT("laid down on the ground"), Patient.GetPose().Feet.Z < 10); Care.ServerExamine(&Patient); } },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("revived after the move"), Patient.GetMedical()->IsConscious()); Mark = Patient.GetActorLocation(); } },
		{ 1.5, [&] { Stock = Pack.Count(TEXT("dressing")); Pack.Drop(FPackGrid::At(Pack.GetItems(), FIntPoint(0, 0))); }, nullptr, [&] { Check(TEXT("dropped item lies on the ground"), Pack.GetReachablePickups().Num() == 1); } },
		{ 1.5, [&] { const TArray<AItemPickup*> Ground = Pack.GetReachablePickups(); if (Ground.Num()) Pack.PickUp(Ground[0]); }, nullptr, [&] { Check(TEXT("and can be picked up again"), Pack.GetReachablePickups().IsEmpty() && Pack.Count(TEXT("defib")) == 4); } },
		{ 1.5, [&] { Me.ServerReloadTables(); }, nullptr, [&] { Check(TEXT("still working after a live table reload"), Care.CanReach(&Patient) && Me.GetMedical()->IsConscious()); } },
		{ 1, [&] { Pack.ServerChooseRole(0); }, nullptr, nullptr },
		{ 1, [&] { Do(EAction::Scan); }, nullptr, [&] { Check(TEXT("a rifleman cannot scan"), !Care.IsBusy() && Care.GetNote().Contains(TEXT("corpsman"))); } },
	};
	RunSteps(Steps);
}

void UDevPilot::RunSteps(TConstArrayView<FPilotStep> Steps)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (TourStep >= Steps.Num())
	{
		if (TourStep++ == Steps.Num())
		{
			UE_LOG(LogFlatline, Log, TEXT("MEDIC done failures=%d"), Failures);
		}
		return;
	}
	const FPilotStep& Step = Steps[TourStep];
	if (!bEntered)
	{
		bEntered = true;
		StepStart = Now;
		if (Step.Enter) Step.Enter();
	}
	if (Step.Hold) Step.Hold();
	if (Now - StepStart >= Step.Seconds)
	{
		if (Step.Leave) Step.Leave();
		++TourStep;
		bEntered = false;
	}
}

void UDevPilot::Surgeon(AFlatlineCharacter& Me, AFlatlineCharacter& Patient)
{
	using namespace Flatline::Medical;
	using EAction = Flatline::Content::ECareAction;
	UCareComponent& Care = *Me.GetCare();
	UPackComponent& Pack = *Me.GetPack();
	const FExamReport& Exam = Care.GetExam();
	const uint8 Head = static_cast<uint8>(ERegion::Head), Chest = static_cast<uint8>(ERegion::Chest);
	const uint8 Lung = static_cast<uint8>(EOrgan::LungL), Brain = static_cast<uint8>(EOrgan::Brain), Heart = static_cast<uint8>(EOrgan::Heart);
	auto Slot = [&](FName Item) { return Pack.GetItems().IndexOfByPredicate([&](const FPackItem& Entry) { return Entry.Item == Item; }); };
	auto Spoiled = [&](FName Item) { const FOrganPart* Part = FPackGrid::Freshest(Pack.GetItems(), Item); return Part ? Part->Damage : -1.f; };
	auto Do = [&](EAction Action, uint8 Arg = 0, FName Item = NAME_None) { Care.ServerStart(&Patient, static_cast<uint8>(Action), Arg, Item); };
	auto GoTo = [&](const FVector& To, double Within) { if (FVector::Dist2D(Me.GetActorLocation(), To) > Within) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); };
	auto Damage = [&](uint8 Organ) { return Exam.OrganDamage.IsValidIndex(Organ) ? Exam.OrganDamage[Organ] : 255; };
	const uint8 ArmR = static_cast<uint8>(ERegion::ArmR), LegL = static_cast<uint8>(ERegion::LegL), LegR = static_cast<uint8>(ERegion::LegR);
	auto StumpOpen = [&](uint8 Region) { return Exam.Wounds.ContainsByPredicate([&](const FExamWound& Wound) { return Wound.Region == Region && Wound.bArterial && !Wound.bDressed; }); };
	auto DrugSeen = [&](FName Drug) { return Exam.Drugs.FindByPredicate([&](const FExamDrug& Seen) { return Seen.Drug == Drug; }); };
	const FVector Bedside(-1250, 0, 0);

	const FPilotStep Steps[] = {
		{ 2, [&] { Pack.ServerChooseRole(2); }, [&] { GoTo(Bedside, 25); }, [&] { Check(TEXT("doctor by the free table"), Pack.GetTier() == 3 && Me.GetHaul()->FindFreeTable()); } },
		{ 1.5, [&] { Me.GetHaul()->ServerLieDown(); }, nullptr, [&] { Check(TEXT("lies down on the table, awake"), Me.GetHaul()->GetTable() && Me.GetMedical()->IsConscious() && Me.GetPose().Lie < -0.95 && Me.GetPose().Feet.Z > 70); } },
		{ 1.5, [&] { Me.GetHaul()->Struggle(); }, nullptr, [&] { Check(TEXT("acting gets up again, beside it"), !Me.GetHaul()->IsHeld() && Me.GetPose().Feet.Z < 10 && Me.GetPose().Lie > -0.05); } },
		{ 3, [&] { Me.ServerHurt(&Patient, Chest, 0, EHurt::Lung); }, [&] { GoTo(Patient.GetActorLocation(), 120); }, [&] { Care.ServerExamine(&Patient); } },
		{ 1, [&] { Do(EAction::Open, Chest); }, nullptr, [&] { Check(TEXT("no surgery without a table"), !Care.IsBusy() && Care.GetNote().Contains(TEXT("table"))); } },
		{ 1, [&] { Care.ServerExamine(nullptr); Me.GetHaul()->ServerHaul(&Patient, EHaul::Carry); }, nullptr, [&] { Check(TEXT("carrying the patient"), Me.GetHaul()->GetLoad() == &Patient); } },
		{ 3.5, nullptr, [&] { GoTo(Bedside, 25); }, nullptr },
		{ 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); }, nullptr, [&] { Check(TEXT("patient laid on the table"), Patient.GetHaul()->GetTable() && Patient.GetPose().Lie < -0.95 && Patient.GetPose().Feet.Z > 70); Care.ServerExamine(&Patient); } },
		{ 2, [&] { Do(EAction::Scan); }, nullptr, [&] { Check(TEXT("scan finds the destroyed lung and no medicine"), (Exam.OrgansLost & (1 << Lung)) && Exam.Drugs.IsEmpty()); Check(TEXT("surgery now would be felt"), Exam.bOnTable && Exam.FlinchPercent == 70); } },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("oxikodon")); }, nullptr, [&] { Check(TEXT("strong painkiller: awake and painless"), Exam.bResponsive && Exam.FlinchPercent == 0 && Pack.Count(TEXT("oxikodon")) == 3); } },
		{ 8.8, [&] { Do(EAction::Open, Chest); }, nullptr, [&] { Check(TEXT("chest open, patient still awake"), Exam.Opened == 1 << Chest && Exam.bResponsive); } },
		{ 31, [&] { Do(EAction::RepairOrgan, Lung); }, nullptr, [&] { Check(TEXT("lung repaired, seen without a scan"), Damage(Lung) == 0 && Exam.OrgansLost == 0 && Pack.Count(TEXT("nanopaste")) == 4); } },
		{ 7, [&] { Do(EAction::RemoveOrgan, Lung); }, nullptr, [&] { Check(TEXT("lung taken out, straight into the cooler"), Exam.OrgansMissing == 1 << Lung && Exam.OrgansLost == 1 << Lung && Pack.Count(TEXT("lung")) == 1 && Slot(TEXT("lung")) == INDEX_NONE); } },
		{ 6, [&] { Pack.Drop(Slot(TEXT("dressing"))); }, nullptr, [&] { Check(TEXT("cooled organ stays fresh"), Spoiled(TEXT("lung")) == 0); } },
		{ 10, [&] { Pack.Cooler(Slot(TEXT("cooler"))); }, nullptr, [&] { Check(TEXT("a loose organ decays"), Slot(TEXT("lung")) != INDEX_NONE && Spoiled(TEXT("lung")) > 0.8 && Spoiled(TEXT("lung")) < 3); } },
		{ 1.5, [&] { Pack.Cooler(Slot(TEXT("lung"))); }, nullptr, [&] { Check(TEXT("back in the cooler"), Slot(TEXT("lung")) == INDEX_NONE && Pack.Count(TEXT("lung")) == 1); } },
		{ 8.8, [&] { Do(EAction::ReplaceOrgan, Lung, TEXT("heart")); Do(EAction::ReplaceOrgan, Lung, TEXT("lung")); }, nullptr, [&] { Check(TEXT("lung put in, keeping its decay"), Exam.OrgansMissing == 0 && Exam.OrgansLost == 0 && Damage(Lung) > 0 && Damage(Lung) < 6 && Pack.Count(TEXT("lung")) == 0); } },
		{ 7, [&] { Do(EAction::RemoveOrgan, Heart); }, nullptr, [&] { Check(TEXT("taking the heart stops the patient"), Exam.OrgansMissing == 1 << Heart && !Exam.bResponsive); } },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("no heart, nothing to shock"), Care.GetNote().Contains(TEXT("no response"))); } },
		{ 8.8, [&] { Do(EAction::ReplaceOrgan, Heart, TEXT("heart")); }, nullptr, [&] { Check(TEXT("heart put in"), Exam.OrgansMissing == 0); } },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("transplanted heart restarts"), Exam.Pulse == 1); } },
		{ 8.8, [&] { Do(EAction::Close, Chest); }, nullptr, [&] { Check(TEXT("closed up"), Exam.Opened == 0); } },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("oxikodon")); }, nullptr, nullptr },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("oxikodon")); }, nullptr, nullptr },
		{ 2, [&] { Do(EAction::Scan); }, nullptr, [&] { const FExamDrug* Seen = DrugSeen(TEXT("oxikodon")); Check(TEXT("too much shows as an overdose, with toxin"), Seen && Seen->Dose == 1 && Seen->Units > 20 && Exam.Toxin > 0); } },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("somnalin")); }, nullptr, [&] { Check(TEXT("anaesthetic puts the patient under"), !Exam.bResponsive && !Patient.GetMedical()->IsConscious()); } },
		{ 2.3, [&] { Do(EAction::Check); }, nullptr, [&] { Check(TEXT("still with a pulse"), Exam.Pulse == 1); } },
		{ 1, [&] { Me.ServerHurt(&Patient, Head, 0, EHurt::Brain); }, nullptr, nullptr },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("a destroyed brain cannot be shocked back"), Exam.Pulse == 2 && Care.GetNote().Contains(TEXT("no response"))); } },
		{ 8.8, [&] { Do(EAction::Open, Head); }, nullptr, [&] { Check(TEXT("head open shows the brain"), Exam.OrgansLost == 1 << Brain); } },
		{ 31, [&] { Do(EAction::RepairOrgan, Brain); }, nullptr, [&] { Check(TEXT("brain repaired"), Exam.OrgansLost == 0); } },
		{ 8.8, [&] { Do(EAction::Close, Head); }, nullptr, nullptr },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("and now the defib works"), Exam.Pulse == 1); } },
		{ 1.5, [&] { Me.ServerHurt(&Patient, ArmR, 80, EHurt::Blast); }, nullptr, [&] { Check(TEXT("a blast takes the arm off"), Exam.Missing == 1 << ArmR && Patient.GetMedical()->GetVisible().Missing == 1 << ArmR && StumpOpen(ArmR)); Check(TEXT("the arm lies in reach"), Pack.Count(TEXT("arm_r")) == 0 && Pack.CountUsable(TEXT("arm_r")) == 1); } },
		{ 16, [&] { Do(EAction::AttachLimb, ArmR); }, nullptr, [&] { Check(TEXT("own arm back on, from the ground"), Exam.Missing == 0 && !StumpOpen(ArmR) && Pack.CountUsable(TEXT("arm_r")) == 0 && Patient.GetMedical()->GetVisible().Missing == 0); } },
		{ 11, [&] { Do(EAction::RemoveLimb, LegL); }, nullptr, [&] { Check(TEXT("leg taken off cleanly"), Exam.Missing == 1 << LegL && !StumpOpen(LegL) && Pack.CountUsable(TEXT("leg_l")) == 1); } },
		{ 6, nullptr, nullptr, [&] { const FOrganPart* Part = Pack.FindPart(TEXT("leg_l")); Check(TEXT("a limb does not decay"), Part && Part->Damage == 0); } },
		{ 1, [&] { Do(EAction::AttachLimb, LegR); }, nullptr, [&] { Check(TEXT("no attaching where a leg already is"), !Care.IsBusy() && Exam.Missing == 1 << LegL); } },
		{ 16, [&] { Do(EAction::AttachLimb, LegL); }, nullptr, [&] { Check(TEXT("leg attached"), Exam.Missing == 0 && Pack.CountUsable(TEXT("leg_l")) == 0); } },
		{ 1.5, [&] { Me.ServerHurt(&Patient, LegR, 12, EHurt::Artery); }, nullptr, [&] { Stock = Exam.Wounds.Num(); Check(TEXT("a fresh wound shows"), Stock > 0 && !Exam.Wounds.Last().bDressed); } },
		{ 1, [&] { Do(EAction::RepairWound, Exam.Wounds.Num() - 1); }, nullptr, [&] { Check(TEXT("no repairing a wound that still bleeds"), !Care.IsBusy() && Care.GetNote().Contains(TEXT("bleeding"))); } },
		{ 8.8, [&] { Do(EAction::Suture, Exam.Wounds.Num() - 1); }, nullptr, nullptr },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("somnalin")); }, nullptr, nullptr },
		{ 11, [&] { Do(EAction::RepairWound, Exam.Wounds.Num() - 1); }, nullptr, [&] { Check(TEXT("surgery repairs a treated wound"), Exam.Wounds.Num() == Stock - 1); } },
		{ 8.8, [&] { Do(EAction::Open, Head); }, nullptr, nullptr },
		{ 8, [&] { Do(EAction::RemoveOrgan, Brain); }, nullptr, [&] { Check(TEXT("brain out, and its player with it"), Exam.OrgansMissing == 1 << Brain && Pack.Count(TEXT("brain")) == 1 && Slot(TEXT("brain")) == INDEX_NONE && !Patient.GetPlayerState()); Fresh = Spoiled(TEXT("brain")); } },
		{ 6, nullptr, nullptr, [&] { Check(TEXT("a cooled brain stays fresh"), Fresh < 1 && Spoiled(TEXT("brain")) == Fresh); } },
		{ 10, [&] { Pack.Cooler(Slot(TEXT("cooler"))); }, nullptr, [&] { Check(TEXT("a loose brain decays"), Spoiled(TEXT("brain")) > Fresh + 0.8 && Spoiled(TEXT("brain")) < 3); } },
		{ 1.5, [&] { Care.ServerExamine(nullptr); }, [&] { GoTo(FVector(-1250, -330, 0), 25); }, nullptr },
		{ 1.5, nullptr, [&] { GoTo(FVector(-1420, -330, 0), 25); }, [&] { Check(TEXT("at brain storage"), Pack.FindStorage() != nullptr); } },
		{ 1.5, [&] { Pack.ServerStoreBrains(); }, nullptr, [&] { Check(TEXT("brain stored, with its owner's name"), Pack.Count(TEXT("brain")) == 0 && Pack.FindStorage()->Brains.Num() == 1 && !Pack.FindStorage()->Brains[0].Whose.IsEmpty() && Pack.FindStorage()->Brains[0].Damage > 0); } },
		{ 16, nullptr, nullptr, [&] { Check(TEXT("storage repairs it"), Pack.FindStorage()->Brains.Num() == 1 && Pack.FindStorage()->Brains[0].Damage == 0); } },
		{ 1.5, [&] { Pack.ServerTakeBrain(0); }, nullptr, [&] { Check(TEXT("taken back out"), Pack.Count(TEXT("brain")) == 1 && Pack.FindStorage()->Brains.IsEmpty()); } },
		{ 1.5, nullptr, [&] { GoTo(FVector(-1250, -330, 0), 25); }, nullptr },
		{ 2, nullptr, [&] { GoTo(Bedside, 25); }, [&] { Care.ServerExamine(&Patient); } },
		{ 10, [&] { Do(EAction::ReplaceOrgan, Brain, TEXT("brain")); }, nullptr, [&] { Check(TEXT("brain in, and its player back"), Exam.OrgansMissing == 0 && Pack.Count(TEXT("brain")) == 0 && Patient.GetPlayerState()); } },
		{ 8.8, [&] { Do(EAction::Close, Head); }, nullptr, nullptr },
		{ 5.8, [&] { Do(EAction::Defib); }, nullptr, [&] { Check(TEXT("alive again after the transfer"), Exam.Pulse == 1); } },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("toradol")); }, nullptr, nullptr },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("dexalin")); }, nullptr, [&] { Check(TEXT("oxygen medicine given"), Pack.Count(TEXT("dexalin")) == 3); } },
		{ 2, [&] { Do(EAction::Scan); }, nullptr, [&] { const FExamDrug* Seen = DrugSeen(TEXT("toradol")); Kept = Seen ? Seen->Units : 0; Check(TEXT("both in the blood"), Kept > 5 && DrugSeen(TEXT("dexalin"))); } },
		{ 2.3, [&] { Do(EAction::Medicate, 0, TEXT("dyloven")); }, nullptr, nullptr },
		{ 8, nullptr, nullptr, nullptr },
		{ 2, [&] { Do(EAction::Scan); }, nullptr, [&] { const FExamDrug* Seen = DrugSeen(TEXT("toradol")); Check(TEXT("the antitoxin purges the others"), DrugSeen(TEXT("dyloven")) && (Seen ? Seen->Units : 0) <= Kept - 4); } }, // under 1 would wear off by itself
		{ 1.5, [&] { Care.ServerExamine(nullptr); }, [&] { GoTo(FVector(-1250, 330, 0), 25); }, nullptr },
		{ 1.5, nullptr, [&] { GoTo(FVector(-1420, 330, 0), 25); }, [&] { Check(TEXT("at the supply cabinet"), Pack.IsAtCabinet()); } },
		{ 1.5, [&] { Stock = Pack.Count(TEXT("nanopaste")); Pack.ServerTakeSupply(TEXT("nanopaste")); }, nullptr, [&] { Check(TEXT("took supplies"), Pack.Count(TEXT("nanopaste")) > Stock); } },
	};
	RunSteps(Steps);
}

void UDevPilot::Tour(AFlatlineCharacter& Me, APlayerController& Player)
{
	using namespace Flatline::Medical;
	const double Now = GetWorld()->GetTimeSeconds();
	UFlatlineMovement& Move = *Me.GetFlatlineMovement();
	UWeaponComponent& Gun = *Me.GetWeapon();
	auto LookAt = [&](const FVector& Point) { Player.SetControlRotation((Point - Me.GetEyeLocation()).Rotation()); };
	auto Pull = [&] { Gun.SetTrigger(true); Gun.SetTrigger(false); };
	auto Hurt = [&](ERegion Region, double Damage) { FHit Hit; Hit.Region = Region; Hit.Damage = Damage; Me.GetMedical()->TakeHit(Hit, false); };
	const FVector Heart(0, 0, 141);
	AFlatlineHUD* Menu = Cast<AFlatlineHUD>(Player.GetHUD());
	AFlatlineCharacter* Dummy = nullptr; // the casualty nearest the range's origin
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->GetPlayerState() && (!Dummy || It->GetActorLocation().SizeSquared2D() < Dummy->GetActorLocation().SizeSquared2D())) Dummy = *It;
	}

	struct FStep { const TCHAR* Name; double Seconds; TFunction<void()> Enter; TFunction<void()> Hold; };
	const FStep Steps[] = {
		{ TEXT("settle"), 25, [&] { LookAt(Heart); }, nullptr }, // first run compiles shaders
		{ TEXT("stand"), 1, nullptr, nullptr },
		{ TEXT("focus_rifle"), 1, [&] { Gun.Select(0); Gun.bFocus = true; }, nullptr },
		{ TEXT("shot"), 0.05, Pull, nullptr },
		{ TEXT("casualty_down"), 2.5, nullptr, nullptr },
		{ TEXT("reload"), 0.8, [&] { Gun.bFocus = false; Gun.Reload(); }, nullptr },
		{ TEXT("crouch"), 1, [&] { Move.WantedStance = EStance::Crouch; }, nullptr },
		{ TEXT("prone"), 1, [&] { Move.WantedStance = EStance::Prone; }, nullptr },
		{ TEXT("stand_again"), 1, [&] { Move.WantedStance = EStance::Stand; }, nullptr },
		{ TEXT("lean_right"), 0.6, [&] { Me.ServerSetLean(1); }, nullptr },
		{ TEXT("walk"), 0.8, [&] { Me.ServerSetLean(0); Player.SetControlRotation(FRotator::ZeroRotator); }, [&] { Me.AddMovementInput(FVector(1, 0, 0)); } },
		{ TEXT("sprint"), 0.8, [&] { Move.bWantsSprint = true; }, [&] { Me.AddMovementInput(FVector(1, 0, 0)); } },
		{ TEXT("sprint_backwards_is_a_walk"), 0.8, nullptr, [&] { Me.AddMovementInput(FVector(-1, 0, 0)); } },
		{ TEXT("one_bad_leg"), 0.8, [&] { Move.bWantsSprint = false; Hurt(ERegion::LegL, 100); }, [&] { Me.AddMovementInput(FVector(1, 0, 0)); } },
		{ TEXT("both_legs_crawl"), 1.2, [&] { Hurt(ERegion::LegR, 100); }, [&] { Me.AddMovementInput(FVector(1, 0, 0)); } },
		{ TEXT("range_reset"), 1, [&] { Me.ServerResetRange(); }, [&] { LookAt(Heart); } },
		{ TEXT("organs"), 0.5, [&] { Player.ConsoleCommand(TEXT("flatline.ShowOrgans 1")); }, nullptr },
		{ TEXT("one_arm_rifle"), 0.3, [&] { Player.ConsoleCommand(TEXT("flatline.ShowOrgans 0")); Hurt(ERegion::ArmL, 100); Gun.Select(0); Pull(); }, nullptr },
		{ TEXT("role_corpsman"), 1, [&] { Me.ServerResetRange(); Me.GetPack()->ServerChooseRole(1); }, nullptr },
		{ TEXT("pack"), 1, [&] { Menu->OpenPack(); }, nullptr },
		{ TEXT("pack_moving"), 0.5, [&] { Menu->Navigate(0, 1); Menu->Accept(); }, nullptr },
		{ TEXT("own_wounds"), 1.5, [&] { Menu->Close(); Me.ServerHurt(&Me, 5, 16, EHurt::Bone); Me.ServerHurt(&Me, 5, 16, EHurt::Bone); Me.ServerHurt(&Me, 1, 15, 0); Menu->OpenMedical(); }, nullptr },
		{ TEXT("treating"), 1, [&] { Me.GetCare()->ServerStart(&Me, 1, 0, NAME_None); }, nullptr },
		{ TEXT("in_pain"), 1, [&] { Menu->Close(); Me.ServerHurt(&Me, 1, 10, 0); }, nullptr },
		{ TEXT("collapse"), 1.5, [&] { Me.ServerHurt(&Me, 0, 30, 0); }, nullptr },
		{ TEXT("reset_2"), 1, [&] { Me.ServerResetRange(); }, nullptr },
		{ TEXT("to_casualty"), 3.2, nullptr, [&] { if (Dummy) { LookAt(Dummy->GetPose().Feet + FVector(0, 0, 60)); if (FVector::Dist2D(Me.GetActorLocation(), Dummy->GetActorLocation()) > 130) Me.AddMovementInput((Dummy->GetActorLocation() - Me.GetActorLocation()).GetSafeNormal2D()); } } },
		{ TEXT("casualty_exam"), 3, [&] { Me.ServerHurt(Dummy, 5, 40, EHurt::Bone | EHurt::Artery); Me.ServerHurt(Dummy, 1, 50, EHurt::Arrest); Menu->OpenMedical(); }, nullptr },
		{ TEXT("casualty_scan"), 1.6, [&] { Me.GetCare()->ServerStart(Dummy, 7, 0, NAME_None); }, nullptr },
		{ TEXT("drag"), 3, [&] { Menu->Close(); Me.GetHaul()->ServerHaul(Dummy, EHaul::Drag); }, [&] { Me.AddMovementInput(FVector(-1, 0, 0)); LookAt(Dummy->GetPose().Feet); } },
		{ TEXT("carry"), 1, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Drag); }, nullptr },
		{ TEXT("carrying"), 1.5, [&] { Me.GetHaul()->ServerHaul(Dummy, EHaul::Carry); }, [&] { Me.AddMovementInput(FVector(1, 0, 0)); } },
		{ TEXT("theatre_reset"), 1, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); Me.ServerResetRange(); }, nullptr },
		{ TEXT("theatre_fetch"), 3.2, [&] { Me.GetPack()->ServerChooseRole(2); }, [&] { LookAt(Dummy->GetPose().Feet + FVector(0, 0, 60)); if (FVector::Dist2D(Me.GetActorLocation(), Dummy->GetActorLocation()) > 130) Me.AddMovementInput((Dummy->GetActorLocation() - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("theatre_carry"), 5, [&] { Me.ServerHurt(Dummy, 1, 20, EHurt::Lung); Me.GetHaul()->ServerHaul(Dummy, EHaul::Carry); }, [&] { const FVector Bed(-1240, 0, 0); LookAt(FVector(-1350, 0, 80)); if (FVector::Dist2D(Me.GetActorLocation(), Bed) > 25) Me.AddMovementInput((Bed - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("on_table"), 1.5, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); }, [&] { LookAt(FVector(-1350, 0, 90)); } },
		{ TEXT("surgery_ready"), 3, [&] { Menu->OpenMedical(); Me.ServerHurt(Dummy, static_cast<uint8>(ERegion::ArmL), 80, EHurt::Blast); Me.GetCare()->ServerStart(Dummy, 12, 0, TEXT("oxikodon")); }, nullptr },
		{ TEXT("surgery_open"), 9, [&] { Me.GetCare()->ServerStart(Dummy, 13, 1, NAME_None); }, nullptr },
		{ TEXT("surgery_repairing"), 5, [&] { Me.GetCare()->ServerStart(Dummy, 14, 2, NAME_None); }, nullptr },
		{ TEXT("surgery_scan"), 2.5, [&] { Me.GetCare()->ServerCancel(); Me.GetCare()->ServerStart(Dummy, 7, 0, NAME_None); }, nullptr },
		{ TEXT("organ_removed"), 7, [&] { Me.GetCare()->ServerStart(Dummy, 16, 3, NAME_None); }, nullptr },
		{ TEXT("limb_on_floor"), 1, [&] { Menu->Close(); }, [&] { LookAt(FVector(-1275, -85, 0)); } },
		{ TEXT("limb_lost_view"), 1, [&] { Menu->Close(); }, [&] { LookAt(FVector(-1350, 0, 90)); } },
		{ TEXT("brain_out"), 1, [&] { Me.ServerHurt(Dummy, 0, 0, EHurt::Extract); }, [&] { LookAt(FVector(-1350, 0, 90)); } },
		{ TEXT("brain_carried"), 15, [&] { for (AItemPickup* Pickup : Me.GetPack()->GetReachablePickups()) { if (Pickup->Stack.Item == TEXT("brain")) Me.GetPack()->PickUp(Pickup); } const int32 Cooler = Me.GetPack()->GetItems().IndexOfByPredicate([](const FPackItem& Item) { return Item.Item == TEXT("cooler"); }); Me.GetPack()->Cooler(Cooler); }, [&] { const FVector To(-1250, -330, 0); if (FVector::Dist2D(Me.GetActorLocation(), To) > 25) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("storage_view"), 1.5, nullptr, [&] { const FVector To(-1400, -330, 0); LookAt(FVector(-1500, -420, 80)); if (FVector::Dist2D(Me.GetActorLocation(), To) > 25) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("storage"), 1, [&] { Me.GetPack()->ServerStoreBrains(); Menu->OpenPack(); }, nullptr },
		{ TEXT("from_storage"), 1.5, [&] { Menu->Close(); }, [&] { const FVector To(-1230, -330, 0); if (FVector::Dist2D(Me.GetActorLocation(), To) > 25) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("past_table"), 1.8, nullptr, [&] { const FVector To(-1230, 330, 0); if (FVector::Dist2D(Me.GetActorLocation(), To) > 25) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("to_cabinet"), 2.5, [&] { Menu->Close(); }, [&] { const FVector To(-1400, 330, 0); if (FVector::Dist2D(Me.GetActorLocation(), To) > 25) Me.AddMovementInput((To - Me.GetActorLocation()).GetSafeNormal2D()); } },
		{ TEXT("cabinet"), 1, [&] { Menu->OpenPack(); }, nullptr },
		{ TEXT("reset_3"), 1, [&] { Menu->Close(); }, nullptr },
		{ TEXT("reset_4"), 1, [&] { Me.GetHaul()->ServerHaul(nullptr, EHaul::Carry); Me.ServerResetRange(); }, nullptr },
		{ TEXT("own_brain_out"), 1, [&] { Stock = 0; Me.ServerHurt(&Me, 0, 0, EHurt::Extract); }, nullptr },
		{ TEXT("bleeding_out"), 20, [&] { for (int32 i = 0; i < 12; ++i) Hurt(ERegion::Chest, 200); }, nullptr },
		{ TEXT("unconscious"), 14, nullptr, nullptr },
		{ TEXT("unconscious_watching"), 2, [&] { Player.SetControlRotation(FRotator(-15, 200, 0)); Me.ServerWatchNext(); }, nullptr },
	};
	if (TourStep >= UE_ARRAY_COUNT(Steps))
	{
		UE_LOG(LogFlatline, Log, TEXT("TOUR done"));
		Player.ConsoleCommand(TEXT("quit"));
		return;
	}
	const FStep& Step = Steps[TourStep];
	if (!bEntered)
	{
		bEntered = true;
		StepStart = Now;
		if (Step.Enter) Step.Enter();
	}
	if (Step.Hold) Step.Hold();
	if (Now - StepStart >= Step.Seconds)
	{
		const FOwnVitals& V = Me.GetMedical()->GetVitals();
		const FRotator View = Me.GetControlRotation();
		UE_LOG(LogFlatline, Log, TEXT("TOUR %s speed=%.0f stance=%d eye=%.0f lean=%.2f weapon=%d rounds=%d chamber=%d blood=%d oxy=%d arms=%d condition=%d pitch=%.1f yaw=%.1f"), Step.Name,
			Me.GetVelocity().Size2D(), static_cast<int32>(Move.GetStance()), Me.GetEyeLocation().Z - Me.GetPose().Feet.Z, Me.GetPose().Lean, Gun.GetIndex(),
			Gun.GetGun().Rounds, Gun.GetGun().bChambered, V.BloodMl, V.Oxygen, V.Arms, V.Condition, FRotator::NormalizeAxis(View.Pitch), FRotator::NormalizeAxis(View.Yaw));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%02d_%s.png"), TourStep, Step.Name), true, false);
		++TourStep;
		bEntered = false;
	}
}
