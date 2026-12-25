#include "DevPilot.h"

#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "MedicalComponent.h"
#include "Misc/CommandLine.h"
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

void UDevPilot::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	APlayerController* Player = World->GetFirstPlayerController();
	AFlatlineCharacter* Me = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
	if (!Me || !Me->GetPlayerState())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const FString Mode = PilotMode();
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

	if (Mode == TEXT("strafe"))
	{
		const bool bRight = FMath::Fmod(Now, 3.0) < 1.5;
		Me->AddMovementInput(FVector(1, 0, 0), bRight ? 1 : -1); // across the line between the player starts
		if (!Me->GetMedical()->IsConscious() && Now > NextShot)
		{
			NextShot = Now + 1;
			Me->ServerResetRange();
		}
	}
	else if (Mode == TEXT("shoot") && Other)
	{
		const FVector Chest = Other->GetPose().Feet + FVector(0, 0, Other->GetPose().Stature * 0.72);
		Player->SetControlRotation((Chest - Me->GetEyeLocation()).Rotation());
		if (Now > NextShot && Other->GetMedical()->IsConscious() && Other->GetVelocity().Size2D() > 400)
		{
			NextShot = Now + 0.4;
			if (Me->GetWeapon()->GetFeed().Rounds == 0)
			{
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

	if (Now > NextReport)
	{
		NextReport = Now + 1;
		const FOwnVitals& V = Me->GetMedical()->GetVitals();
		UE_LOG(LogFlatline, Log, TEXT("PILOT %s pos=%s speed=%.0f blood=%d oxy=%d bleed=%d conscious=%d ping=%.0f other_bleeding=%d other_conscious=%d other_blood_known=%d"),
			*Mode, *Me->GetActorLocation().ToCompactString(), Me->GetVelocity().Size2D(), V.BloodMl, V.Oxygen, V.BleedMlMin, Me->GetMedical()->IsConscious(),
			Me->GetPlayerState()->GetPingInMilliseconds(), Other ? Other->GetMedical()->GetVisible().Bleeding : -1,
			Other ? Other->GetMedical()->IsConscious() : -1, Other ? Other->GetMedical()->GetVitals().BloodMl : -1);
	}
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

	struct FStep { const TCHAR* Name; double Seconds; TFunction<void()> Enter; TFunction<void()> Hold; };
	const FStep Steps[] = {
		{ TEXT("settle"), 25, [&] { LookAt(Heart); }, nullptr }, // first run compiles shaders
		{ TEXT("stand"), 1, nullptr, nullptr },
		{ TEXT("focus_rifle"), 1, [&] { Gun.Select(1); Gun.bFocus = true; }, nullptr },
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
		{ TEXT("one_arm_rifle"), 0.3, [&] { Player.ConsoleCommand(TEXT("flatline.ShowOrgans 0")); Hurt(ERegion::ArmL, 100); Gun.Select(1); Pull(); }, nullptr },
		{ TEXT("bleeding_out"), 20, [&] { for (int32 i = 0; i < 12; ++i) Hurt(ERegion::Chest, 200); }, nullptr },
		{ TEXT("unconscious"), 14, nullptr, nullptr },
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
			Gun.GetFeed().Rounds, Gun.GetFeed().bChambered, V.BloodMl, V.Oxygen, V.Arms, V.Condition, FRotator::NormalizeAxis(View.Pitch), FRotator::NormalizeAxis(View.Yaw));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%02d_%s.png"), TourStep, Step.Name), true, false);
		++TourStep;
		bEntered = false;
	}
}
