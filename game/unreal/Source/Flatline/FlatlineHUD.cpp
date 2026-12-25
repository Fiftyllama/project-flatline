#include "FlatlineHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "FlatlineCharacter.h"
#include "GameFramework/PlayerState.h"
#include "MedicalComponent.h"
#include "WeaponComponent.h"

void AFlatlineHUD::DrawHUD()
{
	Super::DrawHUD();
	const AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn());
	if (!Me)
	{
		return;
	}
	const float S = Canvas->SizeY / 720.f;
	UFont* Font = GEngine->GetMediumFont();
	const UMedicalComponent* Medical = Me->GetMedical();
	const UWeaponComponent* Weapon = Me->GetWeapon();
	const FLinearColor Pale(0.86f, 0.84f, 0.76f);

	if (!Medical->IsConscious())
	{
		DrawText(TEXT("You are unconscious."), Pale, Canvas->SizeX * 0.5f - 90 * S, Canvas->SizeY * 0.5f, Font, S);
	}
	else
	{
		const FVector Aim = Project(Me->GetEyeLocation() + Me->GetAimDirection() * 5000);
		DrawRect(FLinearColor(0, 0, 0, 0.6f), Aim.X - 2.5f * S, Aim.Y - 2.5f * S, 5 * S, 5 * S);
		DrawRect(FLinearColor::White, Aim.X - 1.5f * S, Aim.Y - 1.5f * S, 3 * S, 3 * S);
		if (Weapon->GetConfirm() > 0)
		{
			for (const float X : { -1.f, 1.f })
			{
				for (const float Y : { -1.f, 1.f })
				{
					DrawLine(Aim.X + X * 6 * S, Aim.Y + Y * 6 * S, Aim.X + X * 12 * S, Aim.Y + Y * 12 * S, FLinearColor(1, 0.5f, 0.08f), 2.5f * S);
				}
			}
		}
		const FWeaponFeed& Feed = Weapon->GetFeed();
		const TCHAR* Chamber = Weapon->IsReloading() ? TEXT("reloading") : Feed.bChambered ? TEXT("+1") : Feed.Rounds ? TEXT("EMPTY - F to chamber") : TEXT("EMPTY - R to reload");
		DrawText(FString::Printf(TEXT("%s   %s   Mag %d / Spare %d"), *Weapon->GetSpec().Name, Chamber, Feed.Rounds, Feed.Spare), Pale, 24 * S, Canvas->SizeY - 40 * S, Font, S);
		if (Me->GetFlatlineMovement()->IsStandBlocked())
		{
			DrawText(TEXT("No room to stand"), Pale, 24 * S, Canvas->SizeY - 64 * S, Font, S);
		}
	}

	if (Weapon->bShowDetails)
	{
		static const TCHAR* Conditions[] = { TEXT("healthy"), TEXT("impaired"), TEXT("delirious"), TEXT("unconscious"), TEXT("arrest"), TEXT("unviable body") };
		const FOwnVitals& V = Medical->GetVitals();
		DrawText(FString::Printf(TEXT("[dev] %s\nblood %d ml, losing %d ml/min\nOXY %d   stamina %d   arms %d   leg damage %d%%\nrevival window %d s\nspeed %.0f cm/s   ping %.0f ms"),
			Conditions[FMath::Min<int32>(V.Condition, UE_ARRAY_COUNT(Conditions) - 1)], V.BloodMl, V.BleedMlMin, V.Oxygen, V.Stamina, V.Arms, V.LegLoad, V.WindowSec,
			Me->GetVelocity().Size2D(), Me->GetPlayerState() ? Me->GetPlayerState()->GetPingInMilliseconds() : 0.f), Pale, 24 * S, 24 * S, Font, S);
	}
}
