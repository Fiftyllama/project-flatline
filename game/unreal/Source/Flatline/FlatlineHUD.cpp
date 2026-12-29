#include "FlatlineHUD.h"

#include "Brain.h"
#include "Device.h"
#include "CareComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "FlatlineCharacter.h"
#include "FlatlineSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"
#include "PackComponent.h"
#include "Round.h"
#include "Session.h"
#include "Theatre.h"
#include "WeaponComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	const FLinearColor Red(0.35f, 0.03f, 0.025f);
	const TCHAR* RegionNames[] = { TEXT("Head"), TEXT("Chest"), TEXT("Groin"), TEXT("Left arm"), TEXT("Right arm"), TEXT("Left leg"), TEXT("Right leg") };
	const TCHAR* OrganNames[] = { TEXT("brain"), TEXT("heart"), TEXT("left lung"), TEXT("right lung"), TEXT("liver"), TEXT("eyes"), TEXT("ears") };
	const Content::FItemSpec& ItemSpec(FName Item) { return Content::GetMedicalTables()->Items.FindChecked(Item); }
}

// ---- Menu input ----

void AFlatlineHUD::OpenPage(EPage NewPage)
{
	Page = NewPage;
	Focus = 0;
	Held = INDEX_NONE;
	bAccept = bClick = false;
	APlayerController* Player = GetOwningPlayerController();
	Player->SetShowMouseCursor(Page != EPage::None);
	if (Page == EPage::None)
	{
		Player->SetInputMode(FInputModeGameOnly());
	}
	else
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Player->SetInputMode(Mode);
	}
}

void AFlatlineHUD::OpenMedical()
{
	AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn());
	if (Me && Me->GetMedical()->IsConscious())
	{
		AFlatlineCharacter* Patient = Me->GetCare()->FindPatient();
		Me->GetWeapon()->SetTrigger(false);
		Me->GetCare()->ServerExamine(Patient ? Patient : Me);
		Region = 255;
		FirstWound = 0;
		Opened = GetWorld()->GetTimeSeconds();
		OpenPage(EPage::Medical);
	}
}

void AFlatlineHUD::OpenPack()
{
	AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn());
	if (Me && Me->GetMedical()->IsConscious())
	{
		Me->GetWeapon()->SetTrigger(false);
		OpenPage(EPage::Pack);
	}
}

void AFlatlineHUD::Close()
{
	if (AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn()); Me && Page == EPage::Medical)
	{
		Me->GetCare()->ServerCancel();
		Me->GetCare()->ServerExamine(nullptr);
	}
	if (AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn()); Me && Me->GetPack()->GetSearched().Body)
	{
		Me->GetPack()->ServerSearch(nullptr);
	}
	OpenPage(EPage::None);
}

void AFlatlineHUD::MedicalButton()
{
	const APlayerController* Player = GetOwningPlayerController();
	if (Player->IsInputKeyDown(EKeys::Gamepad_DPad_Down))
	{
		Navigate(0, 1);
	}
	else if (Page == EPage::Medical)
	{
		Close();
	}
	else
	{
		OpenMedical();
	}
}

void AFlatlineHUD::PackButton()
{
	const bool bWasPack = Page == EPage::Pack;
	Close();
	if (!bWasPack)
	{
		OpenPack();
	}
}

void AFlatlineHUD::MapButton()
{
	const AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn());
	const bool bWasMap = Page == EPage::Map;
	Close();
	if (!bWasMap && Me && Me->GetMedical()->IsConscious())
	{
		Me->GetWeapon()->SetTrigger(false);
		OpenPage(EPage::Map);
	}
}

void AFlatlineHUD::DrawMap(const AFlatlineCharacter& Me)
{
	DrawTabs();
	if (Page != EPage::Map)
	{
		return;
	}
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Me.GetPlayerState());
	const uint8 Side = Me.GetSide();
	Text(150, 78, FString::Printf(TEXT("Squad %d"), Mine ? Mine->Squad : 0), Pale, 1.4f);
	if (!Mine || !Side || !Tables.Roles[Me.GetPack()->GetRole()].bMap)
	{
		Text(150, 150, Side ? TEXT("Only a squad leader has the map") : TEXT("There is no map on the training range"), Pale * 0.8f);
		return;
	}

	// The own base is on the left, whichever side this is.
	constexpr float Left = 150, Top = 124, Wide = 980;
	const float High = Wide * Tables.MapCm.Y / Tables.MapCm.X;
	const double Turned = Side == 2 ? -1 : 1;
	auto Place = [&](const FVector& At) { return FVector2D(Left + Wide * (Turned * At.X / Tables.MapCm.X + 0.5), Top + High * (Turned * At.Y / Tables.MapCm.Y + 0.5)); };
	Panel(Left, Top, Wide, High, FLinearColor(0.03f, 0.05f, 0.06f));
	for (double X = 10000; X < Tables.MapCm.X; X += 10000) Panel(Left + Wide * X / Tables.MapCm.X, Top, 1, High, FLinearColor(0.06f, 0.09f, 0.1f)); // every 100 m
	for (double Y = 10000; Y < Tables.MapCm.Y; Y += 10000) Panel(Left, Top + High * Y / Tables.MapCm.Y, Wide, 1, FLinearColor(0.06f, 0.09f, 0.1f));
	for (TActorIterator<AZone> It(GetWorld()); It; ++It)
	{
		const AResourcePoint* Point = Cast<AResourcePoint>(*It);
		const FVector2D At = Place(It->GetActorLocation());
		const FLinearColor Color = It->Side == 0 ? Pale : It->Side == Side ? Teal : Amber;
		Panel(At.X - 9, At.Y - 9, 18, 18, Color * 0.35f);
		Text(At.X - (Point ? 5 : 16), At.Y - (Point ? 8 : 26), Point ? Point->Label : FString(TEXT("Base")), Color, Point ? 0.8f : 0.75f);
	}

	int32 Row = 0;
	auto List = [&](const FString& Name, const FString& Status, const FLinearColor& Color)
	{
		Text(Left + (Row % 2) * 495, Top + High + 14 + (Row / 2) * 26, FString::Printf(TEXT("%d  %s   %s"), Row + 1, *Name, *Status), Color, 0.8f);
		++Row;
	};
	TSet<const APlayerState*> Seen;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const AFlatlinePlayerState* Mate = Cast<AFlatlinePlayerState>(It->GetPlayerState());
		if (It->GetSide() != Side || (Mate ? Mate->Squad : It->GetAbsentSquad()) != Mine->Squad || (!Mate && !It->IsAbsent()))
		{
			continue;
		}
		Seen.Add(Mate);
		const bool bUp = It->GetMedical()->IsConscious();
		const FLinearColor Color = !bUp ? Amber : It->IsAbsent() ? Pale * 0.6f : Teal;
		const FVector2D At = Place(It->GetPose().Feet);
		const FVector2D Way = FVector2D(FRotator(0, It->GetPose().Yaw, 0).Vector()) * Turned;
		const FVector2D A = ToScreen(At.X, At.Y), B = ToScreen(At.X + Way.X * 13, At.Y + Way.Y * 13);
		DrawLine(A.X, A.Y, B.X, B.Y, Color, 2 * Unit);
		Panel(At.X - 4, At.Y - 4, 8, 8, Color);
		Text(At.X + 6, At.Y + 2, FString::FromInt(Row + 1), Color, 0.75f);
		const FString Name = It->IsAbsent() ? It->GetAbsentName() : *It == &Me ? FString(TEXT("You")) : Mate->GetPlayerName();
		const FString Job = Mate && Tables.Roles.IsValidIndex(Mate->Job) ? Tables.Roles[Mate->Job].Name + TEXT("   ") : FString();
		const FString State = FString(bUp ? TEXT("up") : TEXT("UNCONSCIOUS")) + (It->GetMedical()->GetVisible().Bleeding ? TEXT(", bleeding") : TEXT("")) + (It->IsAbsent() ? TEXT(", disconnected") : TEXT(""));
		List(Name, FString::Printf(TEXT("%s%s   %.0f m"), *Job, *State, FVector::Dist2D(It->GetPose().Feet, Me.GetPose().Feet) / 100), Color);
	}
	for (const APlayerState* Player : GetWorld()->GetGameState()->PlayerArray)
	{
		const AFlatlinePlayerState* Mate = Cast<AFlatlinePlayerState>(Player);
		if (Mate && Mate->Side == Side && Mate->Squad == Mine->Squad && !Seen.Contains(Mate))
		{
			List(Mate->GetPlayerName(), TEXT("without a body"), Amber);
		}
	}
}

void AFlatlineHUD::Turn()
{
	if (Held != INDEX_NONE)
	{
		bHeldTurned = !bHeldTurned;
	}
}

void AFlatlineHUD::Navigate(int32 X, int32 Y)
{
	bPad = true;
	if (!LastRects.IsValidIndex(Focus))
	{
		Focus = 0;
		return;
	}
	// Nearest button in that direction, preferring ones straight ahead.
	const FVector2D From = LastRects[Focus].GetCenter();
	const FVector2D Way(X, Y);
	double Best = TNumericLimits<double>::Max();
	int32 Next = Focus;
	for (int32 i = 0; i < LastRects.Num(); ++i)
	{
		const FVector2D To = LastRects[i].GetCenter() - From;
		const double Ahead = FVector2D::DotProduct(To, Way);
		const double Aside = FMath::Abs(FVector2D::CrossProduct(To, Way));
		if (i != Focus && Ahead > 4 && Ahead + 2.5 * Aside < Best)
		{
			Best = Ahead + 2.5 * Aside;
			Next = i;
		}
	}
	Focus = Next;
}

// ---- Drawing helpers ----

FVector2D AFlatlineHUD::ToScreen(float X, float Y) const
{
	return FVector2D((Canvas->SizeX - 1280 * Unit) / 2 + X * Unit, (Canvas->SizeY - 720 * Unit) / 2 + Y * Unit);
}

void AFlatlineHUD::Panel(float X, float Y, float Width, float Height, FLinearColor Color)
{
	const FVector2D At = ToScreen(X, Y);
	DrawRect(Color, At.X, At.Y, Width * Unit, Height * Unit);
}

void AFlatlineHUD::Text(float X, float Y, const FString& Line, FLinearColor Color, float TextScale)
{
	const FVector2D At = ToScreen(X, Y);
	DrawText(Line, Color, At.X, At.Y, GEngine->GetMediumFont(), Unit * TextScale);
}

bool AFlatlineHUD::Button(float X, float Y, float Width, float Height, const FString& Label, bool bEnabled, FLinearColor Fill, float TextScale)
{
	const FVector2D At = ToScreen(X, Y);
	const FBox2D Rect(At, At + FVector2D(Width, Height) * Unit);
	bool bLit = false;
	if (bEnabled)
	{
		const int32 Index = Rects.Add(Rect);
		if (!bPad && Rect.IsInside(Mouse))
		{
			Focus = Index;
		}
		bLit = bPad ? Focus == Index : Rect.IsInside(Mouse);
	}
	if (bLit)
	{
		Panel(X - 2, Y - 2, Width + 4, Height + 4, Teal);
	}
	Panel(X, Y, Width, Height, bEnabled ? Fill : Fill * FLinearColor(0.5f, 0.5f, 0.5f, 1));
	float TextWidth = 0, TextHeight = 0;
	GetTextSize(Label, TextWidth, TextHeight, GEngine->GetMediumFont(), Unit * TextScale);
	DrawText(Label, bEnabled ? Pale : Pale * 0.45f, At.X + (Width * Unit - TextWidth) / 2, At.Y + (Height * Unit - TextHeight) / 2, GEngine->GetMediumFont(), Unit * TextScale);
	return bLit && (bAccept || (bClick && !bPad));
}

// ---- Frame ----

void AFlatlineHUD::BeginPlay()
{
	Super::BeginPlay();
	if (!IsMenuWorld())
	{
		OpenPage(EPage::None); // the main menu leaves the mouse free, and that outlives the menu's map
	}
}

void AFlatlineHUD::DrawRate()
{
	static double Began = 0;
	static int32 Frames = 0;
	static float Rate = 0;
	const double Now = FPlatformTime::Seconds();
	++Frames;
	if (Now - Began > 0.5)
	{
		Rate = Began > 0 ? Frames / (Now - Began) : 0;
		Began = Now;
		Frames = 0;
	}
	if (UFlatlineSettings::Get().bShowRate)
	{
		Text(1130, 8, FString::Printf(TEXT("%.0f fps  %.1f ms"), Rate, Rate > 0 ? 1000 / Rate : 0), Pale, 0.9f);
	}
}

void AFlatlineHUD::DrawHUD()
{
	Super::DrawHUD();
	AFlatlineCharacter* Me = Cast<AFlatlineCharacter>(GetOwningPawn());
	Unit = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 720.f);
	if (Page == EPage::None && IsMenuWorld())
	{
		OpenFront(Flatline::Session::Problem().IsEmpty() ? EPage::Main : EPage::Join); // refused: straight back to try again
	}
	if (IsFrontOpen())
	{
		BeginMenu();
		DrawFront();
		EndMenu();
		DrawRate();
		return;
	}
	DrawRate();
	DrawRound();
	if (const ABrainView* Brain = Cast<ABrainView>(GetOwningPawn()))
	{
		if (Page != EPage::None)
		{
			OpenPage(EPage::None);
		}
		DrawBrain(*Brain);
	}
	if (!Me)
	{
		return;
	}
	DrawPain(*Me);
	DrawOverlay(*Me);
	DrawFriend(*Me);
	if (Page == EPage::None)
	{
		return;
	}
	if (!Me->GetMedical()->IsConscious())
	{
		Close();
		return;
	}
	BeginMenu();
	Panel(-2000, -1000, 6000, 3000, FLinearColor(0, 0, 0, 0.45f));
	if (Page == EPage::Medical)
	{
		DrawMedical(*Me);
	}
	else if (Page == EPage::Map)
	{
		DrawMap(*Me);
	}
	else
	{
		DrawPack(*Me);
	}
	EndMenu();
}

void AFlatlineHUD::BeginMenu()
{
	float X = 0, Y = 0;
	if (GetOwningPlayerController()->GetMousePosition(X, Y))
	{
		const FVector2D Now(X, Y);
		bPad &= Now.Equals(Mouse, 1); // moving the mouse takes over again
		Mouse = Now;
	}
	if (bClick)
	{
		bPad = false;
	}
	Rects.Reset();
}

void AFlatlineHUD::EndMenu()
{
	LastRects = Rects;
	Focus = FMath::Clamp(Focus, 0, FMath::Max(0, Rects.Num() - 1));
	bAccept = bClick = false;
}

namespace
{
	FString OrganStatus(const FExamReport& Exam, int32 Organ)
	{
		return Exam.OrgansMissing & (1 << Organ) ? FString(TEXT("MISSING")) : Exam.OrgansLost & (1 << Organ) ? FString(TEXT("DESTROYED")) : FString::Printf(TEXT("%d%% damaged"), Exam.OrganDamage[Organ]);
	}

	/** What is worth knowing about a stack besides its name. */
	FString StackStatus(const FPackItem& Item)
	{
		const Content::FItemSpec& Spec = Content::GetMedicalTables()->Items.FindChecked(Item.Item);
		if (Spec.Holds > 0) return FString::Printf(TEXT("%d/%d"), Item.Rounds, Spec.Holds);
		if (Spec.bDevice) return Item.Wear ? FString::Printf(TEXT("%d%% whole"), 100 - Item.Wear) : Item.bMag ? FString::Printf(TEXT("%d rounds"), Item.Rounds) : FString();
		if (Spec.Gun >= 0) return Item.bMag ? TEXT("loaded") : TEXT("no magazine");
		return Spec.Stack > 1 ? FString::Printf(TEXT("x%d"), Item.Count) : FString();
	}

	/** On the same scale as an organ in a body: 100% is destroyed. */
	FString PartStatus(const FOrganPart& Part)
	{
		const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
		if (Tables.Items.FindChecked(Part.Item).Limb)
		{
			const int32 Load = FMath::CeilToInt(100 * (Part.Damage + Part.Burn) / Tables.Config.LimbFailure);
			return (Load <= 0 ? FString(TEXT("sound")) : Load >= 100 ? FString(TEXT("ruined")) : FString::Printf(TEXT("%d%% damaged"), Load)) + (Part.bBroken ? TEXT(", broken") : TEXT(""));
		}
		const int32 Percent = FMath::CeilToInt(100 * Part.Damage / Tables.Config.Organs[static_cast<int32>(Tables.Items.FindChecked(Part.Item).Organs[0])].DestroyedAt);
		return Percent <= 0 ? FString(TEXT("fresh")) : Percent >= 100 ? FString(TEXT("ruined")) : FString::Printf(TEXT("%d%% damaged"), Percent);
	}
}

void AFlatlineHUD::DrawRound()
{
	const AFlatlineGameState* State = GetWorld()->GetGameState<AFlatlineGameState>();
	if (!State || !State->bRound)
	{
		return;
	}
	const uint8 Mine = AFlatlinePlayerState::SideOf(GetOwningPlayerController()->PlayerState);
	if (State->Winner)
	{
		const FString Title = State->Winner == 3 ? FString(TEXT("Draw")) : SideName(State->Winner) + TEXT(" wins");
		const FString Why = State->Why == ERoundEnd::BaseTaken ? SideName(State->Winner == 1 ? 2 : 1) + TEXT("'s base was taken")
			: State->Winner == 3 ? FString(TEXT("Nobody is left conscious on either side")) : SideName(State->Winner == 1 ? 2 : 1) + TEXT(" has nobody left conscious");
		Panel(390, 90, 500, 112, FLinearColor(0.012f, 0.02f, 0.025f, 0.9f));
		Text(410, 102, Title + (State->Winner == Mine ? TEXT(" - your side") : TEXT("")), State->Winner == Mine ? Teal : Amber, 1.4f);
		Text(410, 142, Why, Pale);
		Text(410, 170, FString::Printf(TEXT("New round in %d s"), State->RestartIn), Pale * 0.8f, 0.9f);
		return;
	}
	if (!State->bBegan)
	{
		Text(24, 24, FString::Printf(TEXT("You are %s - waiting for the other side"), *SideName(Mine)), Pale, 0.9f);
		return;
	}
	const AFlatlinePlayerState* Me = Cast<AFlatlinePlayerState>(GetOwningPlayerController()->PlayerState);
	Text(24, 24, FString::Printf(TEXT("You are %s   squad %d%s"), *SideName(Mine), Me ? Me->Squad : 0, Me && Me->bActing ? TEXT("   standing in as quartermaster") : TEXT("")), Pale * 0.8f, 0.9f);
	Text(24, 46, FString::Printf(TEXT("Points %d   +%d / min"), Me ? Me->Pool : 0, Me ? Me->IncomePerMin : 0), Teal, 0.9f);

	// Where things are, at any distance: ours teal, theirs amber, nobody's pale.
	const FVector Eye = GetOwningPlayerController()->PlayerCameraManager->GetCameraLocation();
	TArray<FVector2D, TInlineAllocator<8>> Marks;
	auto Mark = [&](const AZone& Zone, const FString& Name)
	{
		FVector At = Project(Zone.GetActorLocation() + FVector(0, 0, 850));
		if (At.Z > 0 && !IsMenuOpen())
		{
			// One above the other when they line up.
			while (Marks.ContainsByPredicate([&](const FVector2D& Other) { return FMath::Abs(Other.X - At.X) < 130 * Unit && FMath::Abs(Other.Y - At.Y) < 18 * Unit; }))
			{
				At.Y -= 18 * Unit;
			}
			Marks.Add(FVector2D(At.X, At.Y));
			const FString Line = FString::Printf(TEXT("%s  %.0f m"), *Name, FVector::Dist2D(Eye, Zone.GetActorLocation()) / 100);
			DrawText(Line, Zone.Side == 0 ? Pale : Zone.Side == Mine ? Teal : Amber, At.X - 20 * Unit, At.Y - 20 * Unit, GEngine->GetMediumFont(), 0.75f * Unit);
		}
	};
	for (TActorIterator<ABaseZone> It(GetWorld()); It; ++It)
	{
		Mark(**It, It->Side == Mine ? TEXT("Base") : TEXT("Enemy base"));
	}
	const AFlatlineCharacter* Soldier = Cast<AFlatlineCharacter>(GetOwningPawn());
	const AResourcePoint* Here = nullptr;
	for (TActorIterator<AResourcePoint> It(GetWorld()); It; ++It)
	{
		Mark(**It, It->Label);
		Here = Soldier && It->Contains(Soldier->GetPose().Feet) ? *It : Here;
	}
	const int32 Needed = FMath::RoundToInt(Content::GetMedicalTables()->HoldSeconds);
	float Y = 24;
	for (int32 i = 0; i < 2; ++i)
	{
		if (State->Held[i] == 0 && !State->Contested[i])
		{
			continue;
		}
		const bool bOurs = i + 1 == Mine;
		Panel(440, Y - 6, 400, 44, FLinearColor(0.012f, 0.02f, 0.025f, 0.85f));
		Text(454, Y, FString::Printf(TEXT("%s: %d / %d s%s"), bOurs ? TEXT("Enemies hold your base") : TEXT("Holding the enemy base"), State->Held[i], Needed, State->Contested[i] ? TEXT("   CONTESTED") : TEXT("")), bOurs ? Amber : Teal);
		Panel(454, Y + 24, 372, 6, FLinearColor(0.05f, 0.08f, 0.09f));
		Panel(454, Y + 24, 372.f * FMath::Min(1.f, static_cast<float>(State->Held[i]) / Needed), 6, bOurs ? Amber : Teal);
		Y += 52;
	}
	if (Here)
	{
		const int32 Seconds = FMath::RoundToInt(Content::GetMedicalTables()->PointSeconds);
		const FString Holding = Here->bContested ? FString(TEXT("CONTESTED")) : Here->Taker ? FString::Printf(TEXT("%s taking it: %d / %d s"), Here->Taker == Mine ? TEXT("you are") : TEXT("the enemy is"), Here->Held, Seconds)
			: Here->Side == Mine ? FString(TEXT("yours")) : Here->Side ? FString(TEXT("the enemy's")) : FString(TEXT("nobody's"));
		Panel(440, Y - 6, 400, 44, FLinearColor(0.012f, 0.02f, 0.025f, 0.85f));
		Text(454, Y, FString::Printf(TEXT("Point %s: %s"), *Here->Label, *Holding), Here->bContested || Here->Taker == 3 - Mine ? Amber : Teal);
		Panel(454, Y + 24, 372, 6, FLinearColor(0.05f, 0.08f, 0.09f));
		Panel(454, Y + 24, 372.f * FMath::Min(1.f, static_cast<float>(Here->Held) / Seconds), 6, Here->Taker == Mine ? Teal : Amber);
	}
}

void AFlatlineHUD::DrawFriend(const AFlatlineCharacter& Me)
{
	// Friendly fire is on, so a teammate under the sights is named.
	if (!Me.GetSide() || !Me.GetMedical()->IsConscious() || IsMenuOpen())
	{
		return;
	}
	const FVector Eye = Me.GetEyeLocation();
	const FVector Aim = Me.GetAimDirection();
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Chest = It->GetPose().Feet + FVector(0, 0, It->GetPose().Stature * 0.6);
		const FVector To = Chest - Eye;
		const double Along = FVector::DotProduct(To, Aim);
		const bool bNamed = It->IsAbsent() && To.Size() < 2500; // the label over its head says it already
		if (*It == &Me || bNamed || It->GetSide() != Me.GetSide() || Along < 0 || (To - Aim * Along).Size() > 80 + Along * 0.01)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineFriend), false, &Me);
		if (!GetWorld()->LineTraceTestByChannel(Eye, Chest, ECC_Visibility, Params))
		{
			const FVector At = Project(Eye + Aim * 5000);
			DrawText(It->IsAbsent() ? It->GetAbsentName() + TEXT("  (disconnected)") : It->GetPlayerState() ? It->GetPlayerState()->GetPlayerName() : FString(TEXT("Friendly")), Teal, At.X + 16 * Unit, At.Y + 10 * Unit, GEngine->GetMediumFont(), Unit);
			return;
		}
	}
}

void AFlatlineHUD::DrawBrain(const ABrainView& Me)
{
	const FOrganRules& Rules = Content::GetMedicalTables()->Config.Organs[static_cast<int32>(EOrgan::Brain)];
	const int32 Percent = FMath::Min(100, FMath::CeilToInt(100 * Me.GetDamage() / Rules.DestroyedAt));
	const FString Condition = Percent <= 0 ? FString(TEXT("Undamaged")) : Percent >= 100 ? FString(TEXT("Ruined")) : FString::Printf(TEXT("%d%% damaged"), Percent);
	const TCHAR* Where = TEXT("Your brain is lost");
	const TCHAR* Trend = TEXT("");
	switch (Me.GetPlace())
	{
	case EBrainPlace::Carried: Where = Me.IsCooled() ? TEXT("Someone is carrying you in an organ cooler") : TEXT("Someone is carrying you"); break;
	case EBrainPlace::Ground: Where = TEXT("You are lying on the ground"); break;
	case EBrainPlace::Storage: Where = TEXT("You are in brain storage"); break;
	default: break;
	}
	if (Me.GetPlace() == EBrainPlace::Storage)
	{
		Trend = Me.IsNewcomer() ? TEXT(" - you joined late: the base makes you a body, for points") : Percent > 0 ? TEXT(" - being repaired") : TEXT(" - ready for a body");
	}
	else if (Me.GetPlace() != EBrainPlace::Lost)
	{
		Trend = Me.IsCooled() ? TEXT(" - kept fresh") : TEXT(" - decaying");
	}
	const UOperatorComponent* Remote = UOperatorComponent::Of(Me.GetPlayerState());
	if (Remote && IsValid(Remote->GetUsing()))
	{
		DrawDevice(*Remote, FString(Where) + TEXT(" - ") + Condition + Trend, Remote->GetUsing()->GetGun() ? TEXT("Click  fire     T  next") : TEXT("T  next"));
		return;
	}
	Panel(390, 580, 500, 104, FLinearColor(0.012f, 0.02f, 0.025f, 0.85f));
	Text(410, 592, Where, Pale, 1.1f);
	Text(410, 622, Condition + Trend, Percent >= 100 ? Amber : Teal);
	const AFlatlineCharacter* Soldier = Me.IsWatchingBrain() ? nullptr : Cast<AFlatlineCharacter>(Me.GetWatching());
	Text(410, 652, (Soldier ? FString::Printf(TEXT("Watching %s"), Soldier->GetPlayerState() ? *Soldier->GetPlayerState()->GetPlayerName() : TEXT("a soldier")) : FString(TEXT("Watching your brain"))) + (Me.GetPlace() == EBrainPlace::Storage ? TEXT("     Click  someone else     T  turrets and cameras") : TEXT("     Click  watch someone else")), Pale * 0.8f, 0.9f);
}

void AFlatlineHUD::DrawDevice(const UOperatorComponent& Remote, const FString& Who, const FString& Keys)
{
	const ADevice& Device = *Remote.GetUsing();
	const float S = Canvas->SizeY / 720.f;
	const FVector2D Middle(Canvas->SizeX / 2, Canvas->SizeY / 2);
	const Content::FWeaponSpec* Gun = Device.GetGun();
	if (Gun)
	{
		const FVector Mark = Project(Device.GetEye() + Device.DirectionOf(Remote.GetTurn()) * 10000);
		DrawLine(Mark.X - 12 * S, Mark.Y, Mark.X - 4 * S, Mark.Y, Pale, 1.5f * S);
		DrawLine(Mark.X + 4 * S, Mark.Y, Mark.X + 12 * S, Mark.Y, Pale, 1.5f * S);
		DrawLine(Mark.X, Mark.Y + 4 * S, Mark.X, Mark.Y + 12 * S, Pale, 1.5f * S);
		if (Remote.GetConfirm() > 0)
		{
			for (const float X : { -1.f, 1.f })
			{
				for (const float Y : { -1.f, 1.f }) DrawLine(Mark.X + X * 6 * S, Mark.Y + Y * 6 * S, Mark.X + X * 12 * S, Mark.Y + Y * 12 * S, FLinearColor(1, 0.5f, 0.08f), 2.5f * S);
			}
		}
	}
	Panel(390, 606, 500, 78, FLinearColor(0.012f, 0.02f, 0.025f, 0.85f));
	const FString Load = !Gun ? FString() : Device.Rounds ? FString::Printf(TEXT("   %d rounds"), Device.Rounds) : FString(TEXT("   EMPTY - someone has to load it"));
	Text(410, 616, FString::Printf(TEXT("%s%s   %d%% whole%s"), Device.bFixed ? TEXT("Base ") : TEXT(""), *Content::GetMedicalTables()->Items.FindChecked(Device.Item).Name, Device.GetHealthPercent(), *Load), Gun && !Device.Rounds ? Amber : Pale, 1.f);
	Text(410, 640, Who, Teal, 0.85f);
	Text(410, 660, Keys, Pale * 0.8f, 0.85f);
}

void AFlatlineHUD::DrawPain(const AFlatlineCharacter& Me)
{
	// Pain's own signal: red edges that close in and pulse. Blood loss dims the whole picture instead.
	const float Strength = Me.GetMedical()->IsConscious() ? Me.GetMedical()->GetVitals().GetPainTier().Vignette : 0;
	if (Strength <= 0)
	{
		return;
	}
	const float Pulse = 0.8f + 0.2f * FMath::Sin(GetWorld()->GetTimeSeconds() * (3 + 4 * Strength));
	if (!PainEdge)
	{
		constexpr int32 Size = 256;
		TArray<FColor> Pixels;
		Pixels.Reserve(Size * Size);
		for (int32 i = 0; i < Size * Size; ++i)
		{
			const FVector2D At((i % Size + 0.5) / Size * 2 - 1, (i / Size + 0.5) / Size * 2 - 1);
			const double Distance = FMath::Pow(FMath::Pow(FMath::Abs(At.X), 4) + FMath::Pow(FMath::Abs(At.Y), 4), 0.25); // a rounded rectangle
			Pixels.Add(FColor(255, 255, 255, FMath::RoundToInt(255 * FMath::SmoothStep(0.45, 1.1, Distance))));
		}
		PainEdge = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, NAME_None, MakeArrayView(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
		PainEdge->AddressX = PainEdge->AddressY = TA_Clamp;
		PainEdge->UpdateResource();
	}
	// Mild pain draws it larger than the screen, so only the faint inner part shows; worse pain closes it in.
	const float Grow = 0.5f * (1 - Strength * Pulse);
	DrawTexture(PainEdge, -Grow * Canvas->SizeX / 2, -Grow * Canvas->SizeY / 2, Canvas->SizeX * (1 + Grow), Canvas->SizeY * (1 + Grow), 0, 0, 1, 1,
		FLinearColor(0.35f, 0, 0, 0.35f + 0.6f * Strength), BLEND_Translucent);
}

void AFlatlineHUD::DrawTabs()
{
	Panel(120, 60, 1040, 600, FLinearColor(0.012f, 0.02f, 0.025f, 0.96f));
	const EPage Here = Page;
	if (Button(900, 76, 110, 34, Here == EPage::Medical ? TEXT("Pack  I") : TEXT("Medical  M")))
	{
		Close();
		Here == EPage::Medical ? OpenPack() : OpenMedical();
	}
	if (Button(782, 76, 110, 34, Here == EPage::Map ? TEXT("Pack  I") : TEXT("Map  N")))
	{
		Close();
		Here == EPage::Map ? OpenPack() : MapButton();
	}
	if (Button(1020, 76, 120, 34, TEXT("Close")))
	{
		Close();
	}
}

void AFlatlineHUD::DrawMedical(AFlatlineCharacter& Me)
{
	using EAction = Content::ECareAction;
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	UCareComponent& Care = *Me.GetCare();
	const FExamReport& Exam = Care.GetExam();
	AFlatlineCharacter* Patient = Exam.Patient;
	DrawTabs();
	if (Page != EPage::Medical)
	{
		return;
	}
	if (!Patient)
	{
		Text(150, 80, TEXT("Examining..."));
		if (GetWorld()->GetTimeSeconds() > Opened + 1.5)
		{
			Close(); // the patient is out of reach
		}
		return;
	}
	const bool bSelf = Patient == &Me;
	Text(150, 78, bSelf ? TEXT("Checking yourself") : TEXT("Examining casualty"), Pale, 1.4f);
	const TCHAR* Pulse[] = { TEXT("pulse not checked"), TEXT("has a pulse, breathing"), TEXT("NO PULSE, not breathing") };
	Text(150, 108, bSelf ? FString() : FString::Printf(TEXT("%s  /  %s"), Patient->IsAbsent() ? TEXT("DISCONNECTED") : Exam.bResponsive ? TEXT("Responsive") : TEXT("Unresponsive"), Pulse[FMath::Min<int32>(Exam.Pulse, 2)]), Exam.Pulse == 2 ? Amber : Teal);

	// Body, seen from the front: the patient's right is on the viewer's left.
	struct FPlace { ERegion Region; float X, Y, W, H; };
	const FPlace Places[] = { { ERegion::Head, 236, 150, 68, 62 }, { ERegion::ArmR, 150, 218, 54, 170 }, { ERegion::Chest, 210, 218, 120, 104 }, { ERegion::ArmL, 336, 218, 54, 170 },
		{ ERegion::Groin, 210, 328, 120, 54 }, { ERegion::LegR, 206, 388, 60, 160 }, { ERegion::LegL, 274, 388, 60, 160 } };
	uint8 Open = 0, Treated = 0;
	for (const FExamWound& Wound : Exam.Wounds)
	{
		(Wound.bDressed ? Treated : Open) |= 1 << Wound.Region;
	}
	Open &= ~Exam.Tourniquet;
	for (const FPlace& Place : Places)
	{
		const uint8 Index = static_cast<uint8>(Place.Region);
		const uint8 Bit = 1 << Index;
		const FLinearColor Fill = Exam.Missing & Bit ? (Open & Bit ? Red * 0.35f : FLinearColor(0.008f, 0.01f, 0.012f)) : Open & Bit ? Red : (Exam.Fractured & ~Exam.Splinted) & Bit ? FLinearColor(0.3f, 0.15f, 0.02f) : (Treated | Exam.Splinted | Exam.Tourniquet) & Bit ? FLinearColor(0.16f, 0.15f, 0.1f) : FLinearColor(0.045f, 0.075f, 0.09f);
		if (Button(Place.X, Place.Y, Place.W, Place.H, Region == Index ? TEXT("[ ]") : Exam.Missing & Bit ? TEXT("gone") : FString(), true, Fill))
		{
			Region = Region == Index ? 255 : Index;
			FirstWound = 0;
		}
	}
	if (Button(180, 566, 180, 34, TEXT("Whole body"), Region != 255))
	{
		Region = 255;
		FirstWound = 0;
	}

	const bool bBusy = Care.IsBusy();
	auto Offer = [&](float X, float Y, float Width, EAction Action, uint8 Arg, const FString& Label, FName Item = NAME_None)
	{
		const Content::FCareSpec& Spec = Tables.Care[static_cast<int32>(Action)];
		if (Item.IsNone())
		{
			Item = Spec.Item;
		}
		const int32 Stock = Item.IsNone() ? 1 : Me.GetPack()->CountUsable(Item);
		const FString Shown = !Item.IsNone() && Spec.bConsumes ? FString::Printf(TEXT("%s  x%d"), *Label, Stock) : Label;
		if (Button(X, Y, Width, 32, Shown, !bBusy && Stock > 0))
		{
			Care.ServerStart(Patient, static_cast<uint8>(Action), Arg, Item);
		}
	};

	// Injuries, each with the next step it needs.
	float Y = 150;
	Text(430, Y - 24, Region == 255 ? TEXT("Injuries") : RegionNames[Region], Teal);
	TArray<TFunction<void(float)>> Lines;
	const bool bSurgeon = !bSelf && Me.GetPack()->GetTier() >= Tables.Care[static_cast<int32>(EAction::Open)].Tier;
	if (Exam.bOnTable)
	{
		Text(620, Y - 24, Exam.FlinchPercent ? FString::Printf(TEXT("On the table - would feel surgery, %d%% risk per step"), Exam.FlinchPercent) : FString(TEXT("On the table - won't feel surgery")), Exam.FlinchPercent ? Amber : Teal, 0.9f);
	}
	for (const ERegion Site : { ERegion::Head, ERegion::Chest })
	{
		const uint8 i = static_cast<uint8>(Site);
		const bool bOpen = (Exam.Opened & (1 << i)) != 0;
		if ((Region != 255 && Region != i) || (!bOpen && !(bSurgeon && Exam.bOnTable)))
		{
			continue;
		}
		Lines.Add([&, i, bOpen](float At)
		{
			Text(430, At + 7, FString::Printf(TEXT("%s: %s"), RegionNames[i], bOpen ? TEXT("OPEN for surgery") : TEXT("surgery")), bOpen ? Amber : Pale);
			if (bSurgeon) Offer(740, At, 170, bOpen ? EAction::Close : EAction::Open, i, bOpen ? TEXT("Close up") : TEXT("Open"));
		});
		for (int32 Organ = 0; bOpen && Organ < Exam.OrganDamage.Num(); ++Organ)
		{
			if (FPatient::RegionOf(static_cast<EOrgan>(Organ)) != Site || (!bSurgeon && Exam.OrganDamage[Organ] == 0))
			{
				continue;
			}
			Lines.Add([&, Organ](float At)
			{
				const int32 Damage = Exam.OrganDamage[Organ];
				const bool bMissing = (Exam.OrgansMissing & (1 << Organ)) != 0;
				Text(450, At + 7, FString::Printf(TEXT("%s: %s"), OrganNames[Organ], Damage ? *OrganStatus(Exam, Organ) : TEXT("healthy")), Damage ? Amber : Pale);
				if (!bSurgeon)
				{
					return;
				}
				if (!bMissing)
				{
					if (Damage) Offer(740, At, 170, EAction::RepairOrgan, Organ, TEXT("Repair"));
					Offer(920, At, 190, EAction::RemoveOrgan, Organ, TEXT("Take out"));
					return;
				}
				for (const auto& Item : Tables.Items)
				{
					if (Item.Value.Organs.Contains(static_cast<EOrgan>(Organ)))
					{
						const FOrganPart* Part = FPackGrid::Freshest(Me.GetPack()->GetItems(), Item.Key);
						Offer(740, At, 370, EAction::ReplaceOrgan, Organ, Part ? FString::Printf(TEXT("Put in %s (%s)"), Part->Whose.IsEmpty() ? *Item.Value.Name.ToLower() : *(Part->Whose.Left(16) + TEXT("'s brain")), *PartStatus(*Part)) : FString::Printf(TEXT("Put in %s"), *Item.Value.Name.ToLower()), Item.Key);
					}
				}
			});
		}
	}
	for (uint8 i = 0; i < NumRegions; ++i)
	{
		const uint8 Bit = 1 << i;
		if (Region != 255 && Region != i)
		{
			continue;
		}
		const bool bCanOperate = bSurgeon && Exam.bOnTable;
		if (Exam.Missing & Bit)
		{
			Lines.Add([&, i, bCanOperate](float At)
			{
				Text(430, At + 7, FString::Printf(TEXT("%s: MISSING"), RegionNames[i]), Amber);
				if (bCanOperate)
				{
					const FName Item = Tables.LimbItem(static_cast<ERegion>(i));
					const FOrganPart* Part = Me.GetPack()->FindPart(Item);
					Offer(740, At, 370, EAction::AttachLimb, i, Part ? FString::Printf(TEXT("Attach (%s)"), *PartStatus(*Part)) : FString(TEXT("Attach - none in reach")), Item);
				}
			});
		}
		else if (Exam.Disabled & Bit || (bCanOperate && Region == i && i >= static_cast<uint8>(ERegion::ArmL)))
		{
			Lines.Add([&, i, Bit, bCanOperate](float At)
			{
				const bool bUseless = (Exam.Disabled & Bit) != 0;
				Text(430, At + 7, FString::Printf(TEXT("%s: %s"), RegionNames[i], bUseless ? TEXT("too damaged to use") : TEXT("surgery")), bUseless ? Amber : Pale);
				if (bCanOperate) Offer(740, At, 170, EAction::RemoveLimb, i, TEXT("Take off"));
			});
		}
		if (Exam.Fractured & Bit)
		{
			Lines.Add([&, i, Bit](float At)
			{
				const bool bSplinted = (Exam.Splinted & Bit) != 0;
				Text(430, At + 7, FString::Printf(TEXT("%s: broken%s"), RegionNames[i], bSplinted ? TEXT(", splinted") : TEXT("")), bSplinted ? Pale : Amber);
				if (!bSplinted) Offer(740, At, 170, EAction::Splint, i, TEXT("Splint"));
				if (Me.GetPack()->GetTier() >= Tables.Care[static_cast<int32>(EAction::SetFracture)].Tier) Offer(920, At, 190, EAction::SetFracture, i, TEXT("Set bone"));
			});
		}
		if (Exam.OldDamage & Bit && bCanOperate)
		{
			Lines.Add([&, i](float At)
			{
				Text(430, At + 7, FString::Printf(TEXT("%s: old damage"), RegionNames[i]), Pale);
				Offer(740, At, 170, EAction::RepairWound, Content::OldDamageArg + i, TEXT("Repair"));
			});
		}
		if (Exam.Tourniquet & Bit)
		{
			Lines.Add([&, i](float At)
			{
				Text(430, At + 7, FString::Printf(TEXT("%s: tourniquet on"), RegionNames[i]), Pale);
				Offer(740, At, 170, EAction::Release, i, TEXT("Remove"));
			});
		}
	}
	for (int32 i = 0; i < Exam.Wounds.Num(); ++i)
	{
		const FExamWound& Wound = Exam.Wounds[i];
		if (Region != 255 && Region != Wound.Region)
		{
			continue;
		}
		Lines.Add([&, i](float At)
		{
			const bool bPackFirst = Wound.bDeep && !Wound.bPacked;
			const TCHAR* Kind = Wound.bBurn ? TEXT("burn") : Wound.bArterial ? TEXT("ARTERIAL bleed") : Wound.bDeep ? TEXT("deep wound") : TEXT("wound");
			Text(430, At + 7, FString::Printf(TEXT("%s: %s%s"), RegionNames[Wound.Region], Kind, Wound.bDressed ? (Wound.bArterial ? TEXT(", sutured") : TEXT(", dressed")) : Wound.bPacked ? TEXT(", packed") : TEXT("")), Wound.bDressed ? Pale * 0.7f : Amber);
			if (Wound.bDressed && bSurgeon && Exam.bOnTable)
			{
				Offer(740, At, 170, EAction::RepairWound, i, TEXT("Repair"));
			}
			if (!Wound.bDressed)
			{
				if (Wound.bArterial)
				{
					// Anyone can buy time by packing or with a tourniquet; closing it takes a corpsman.
					const bool bCanSuture = Me.GetPack()->GetTier() >= Tables.Care[static_cast<int32>(EAction::Suture)].Tier;
					if (bPackFirst) Offer(690, At, 105, EAction::Pack, i, TEXT("Pack"));
					if (bCanSuture) Offer(801, At, 125, EAction::Suture, i, TEXT("Suture"));
					else Text(801, At + 7, TEXT("needs suturing"), Amber, 0.8f);
				}
				else
				{
					Offer(740, At, 170, bPackFirst ? EAction::Pack : EAction::Dress, i, bPackFirst ? TEXT("Pack") : TEXT("Dress"));
				}
				const bool bLimb = Wound.Region >= static_cast<uint8>(ERegion::ArmL);
				if (bLimb && !(Exam.Tourniquet & (1 << Wound.Region))) Offer(932, At, 178, EAction::Tourniquet, Wound.Region, TEXT("Tourniquet"));
			}
		});
	}
	constexpr int32 PerPage = 6;
	FirstWound = Lines.IsValidIndex(FirstWound) ? FirstWound : 0;
	for (int32 i = FirstWound; i < FMath::Min(Lines.Num(), FirstWound + PerPage); ++i, Y += 38)
	{
		Lines[i](Y);
	}
	if (Lines.IsEmpty())
	{
		Text(430, Y + 7, TEXT("Nothing visible"));
	}
	if (Lines.Num() > PerPage && Button(430, 382, 230, 30, FString::Printf(TEXT("More  (%d-%d of %d)"), FirstWound + 1, FMath::Min(Lines.Num(), FirstWound + PerPage), Lines.Num())))
	{
		FirstWound = FirstWound + PerPage < Lines.Num() ? FirstWound + PerPage : 0;
	}

	// Medicines this role may give
	float DrugX = 430;
	for (const auto& Item : Tables.Items)
	{
		if (!Item.Value.Drug.IsNone() && Me.GetPack()->Count(Item.Key) > 0 && Me.GetPack()->GetTier() >= Tables.Config.Drugs[Item.Value.Drug].Tier)
		{
			Offer(DrugX, 422, 114, EAction::Medicate, 0, Item.Value.Name, Item.Key);
			DrugX += 120; // six fit
		}
	}

	// Whole-patient care
	float X = 430;
	if (!bSelf)
	{
		Offer(X, 462, 130, EAction::Check, 0, TEXT("Check pulse"));
		X += 138;
	}
	if (Me.GetPack()->GetTier() >= 2)
	{
		Offer(X, 462, 90, EAction::Scan, 0, TEXT("Scan"));
		X += 98;
	}
	if (!Exam.bResponsive)
	{
		Offer(X, 462, 80, EAction::Cpr, 0, TEXT("CPR"));
		X += 88;
		if (Me.GetPack()->GetTier() >= 2)
		{
			Offer(X, 462, 120, EAction::Defib, 0, TEXT("Defib"));
			X += 128;
		}
	}
	if (Me.GetPack()->GetTier() >= 2)
	{
		for (const auto& Item : Tables.Items)
		{
			if (!Item.Value.BloodType.IsNone() && Me.GetPack()->Count(Item.Key) > 0)
			{
				Offer(X, 462, 130, EAction::Transfuse, 0, Item.Value.Name, Item.Key);
				X += 138;
			}
		}
	}
	if (!bSelf)
	{
		if (Button(150, 612, 110, 32, TEXT("Drag  G"), !bBusy)) { Close(); Me.GetHaul()->ServerHaul(Patient, EHaul::Drag); return; }
		if (Button(270, 612, 110, 32, TEXT("Carry  H"), !bBusy)) { Close(); Me.GetHaul()->ServerHaul(Patient, EHaul::Carry); return; }
	}

	if (Exam.bScanned)
	{
		FString Organs;
		for (int32 i = 0; i < Exam.OrganDamage.Num(); ++i)
		{
			if (Exam.OrganDamage[i] > 0)
			{
				Organs += FString::Printf(TEXT("%s%s %s"), Organs.IsEmpty() ? TEXT("") : TEXT(", "), OrganNames[i], *OrganStatus(Exam, i));
			}
		}
		Text(430, 506, FString::Printf(TEXT("Scan:  blood %s  %d ml, losing %d ml/min   OXY %d   toxin %d%s"), *Exam.BloodType.ToString(), Exam.BloodMl, Exam.BleedMlMin, Exam.Oxygen, Exam.Toxin,
			Exam.WindowSec ? *FString::Printf(TEXT("   window %d:%02d"), Exam.WindowSec / 60, Exam.WindowSec % 60) : TEXT("")), Teal, 0.9f);
		Text(430, 528, TEXT("Organ damage:  ") + (Organs.IsEmpty() ? TEXT("none") : Organs), Teal, 0.9f);
		FString Drugs;
		bool bOverdose = false;
		for (const FExamDrug& Seen : Exam.Drugs)
		{
			const FDrugRules* Drug = Tables.Config.Drugs.Find(Seen.Drug);
			const TCHAR* Dose[] = { TEXT(""), TEXT(" OVERDOSE"), TEXT(" CRITICAL OVERDOSE") };
			Drugs += FString::Printf(TEXT("%s%s %du (limit %.0f)%s"), Drugs.IsEmpty() ? TEXT("") : TEXT(", "), Drug ? *Drug->Name : TEXT("?"), Seen.Units, Drug ? Drug->OverdoseAt : 0.0, Dose[FMath::Min<int32>(Seen.Dose, 2)]);
			bOverdose |= Seen.Dose > 0;
		}
		Text(430, 548, TEXT("Medicines:  ") + (Drugs.IsEmpty() ? TEXT("none") : Drugs), bOverdose ? Amber : Teal, 0.9f);
	}
	if (bBusy)
	{
		Panel(430, 570, 680, 12, FLinearColor(0.05f, 0.08f, 0.09f));
		Panel(430, 570, 680 * Care.GetProgress(), 12, Teal);
		Text(430, 590, FString::Printf(TEXT("%s   %.1f s   -   keep still"), *Tables.Care[Care.GetJob().Action].Name, Care.GetJob().Seconds * (1 - Care.GetProgress())));
		if (Button(980, 612, 130, 32, TEXT("Stop")))
		{
			Care.ServerCancel();
		}
	}
	else
	{
		Text(430, 575, Care.GetNote(), Pale);
	}
}

void AFlatlineHUD::DrawPack(AFlatlineCharacter& Me)
{
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	UPackComponent& Pack = *Me.GetPack();
	const TArray<FPackItem>& Items = Pack.GetItems();
	DrawTabs();
	if (Page != EPage::Pack)
	{
		return;
	}
	Text(150, 78, FString::Printf(TEXT("Pack - %s"), *Tables.Roles[Pack.GetRole()].Name), Pale, 1.4f);
	constexpr float Cell = 66, Left = 150, Top = 126;
	const bool bHeldSlot = Held == FItemPlace::Long || Held == FItemPlace::Sidearm;
	const FPackItem* InHand = bHeldSlot ? &Pack.GetGun(Held - FItemPlace::Long) : Items.IsValidIndex(Held) ? &Items[Held] : nullptr;
	if (!InHand || InHand->Item.IsNone())
	{
		Held = INDEX_NONE;
		InHand = nullptr;
	}
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FIntRect Area = Items[i].GetArea();
		const FLinearColor Fill = i == Held ? FLinearColor(0.1f, 0.2f, 0.17f) : FLinearColor(0.07f, 0.115f, 0.135f);
		Panel(Left + Area.Min.X * Cell + 2, Top + Area.Min.Y * Cell + 2, Area.Width() * Cell - 4, Area.Height() * Cell - 4, Fill);
	}
	for (int32 Index = 0; Index < Tables.PackGrid.X * Tables.PackGrid.Y; ++Index)
	{
		const FIntPoint At(Index % Tables.PackGrid.X, Index / Tables.PackGrid.X);
		const int32 Here = FPackGrid::At(Items, At);
		FLinearColor Fill(0.03f, 0.05f, 0.06f, Here == INDEX_NONE ? 1.f : 0.f);
		if (InHand)
		{
			TArray<FPackItem> Trial = Items;
			FPackItem Moved = *InHand;
			if (!bHeldSlot)
			{
				Trial.RemoveAt(Held);
			}
			FPackGrid::PutAt(Trial, Moved, At, bHeldTurned);
			if (Moved.Count < InHand->Count)
			{
				Fill = FLinearColor(0.06f, 0.2f, 0.15f, 0.6f); // it can go here
			}
		}
		if (Button(Left + At.X * Cell + 3, Top + At.Y * Cell + 3, Cell - 6, Cell - 6, FString(), true, Fill))
		{
			if (!InHand)
			{
				Held = Here;
				bHeldTurned = Here != INDEX_NONE && Items[Here].bTurned;
			}
			else
			{
				Pack.Move(Held, At.X, At.Y, bHeldTurned);
				Held = INDEX_NONE;
			}
			return; // the lists have changed
		}
	}
	for (const FPackItem& Item : Items)
	{
		const FIntRect Area = Item.GetArea();
		const Content::FItemSpec& Spec = ItemSpec(Item.Item);
		Text(Left + Area.Min.X * Cell + 6, Top + Area.Min.Y * Cell + 7, Spec.Name, Pale, 0.56f);
		const FString Status = Spec.Cools > 0 ? FString::Printf(TEXT("%d/%d organs"), Item.Parts.Num(), Spec.Cools) : Spec.IsPart() ? PartStatus(Item.Parts[0]).Replace(TEXT(" damaged"), TEXT("")) : StackStatus(Item);
		Text(Left + Area.Min.X * Cell + 6, Top + Area.Max.Y * Cell - 24, Status + (Item.Filling > 0 ? TEXT(" +") : Item.Filling < 0 ? TEXT(" -") : TEXT("")), Item.Filling ? Amber : Teal, 0.78f);
	}
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		const uint8 Place = FItemPlace::Long + Slot;
		const FPackItem& Gun = Pack.GetGun(Slot);
		const float At = Top + Slot * 112;
		Text(556, At, Slot ? TEXT("Sidearm") : TEXT("Long gun"), Pale * 0.7f, 0.75f);
		const int32 Kind = InHand ? ItemSpec(InHand->Item).Gun : INDEX_NONE;
		const bool bGoesHere = Kind != INDEX_NONE && Tables.Weapons[Kind].Slot == Slot && Held != Place;
		const FLinearColor Fill = Held == Place ? FLinearColor(0.1f, 0.2f, 0.17f) : bGoesHere ? FLinearColor(0.06f, 0.2f, 0.15f) : FLinearColor(0.045f, 0.075f, 0.09f);
		if (Button(556, At + 20, 130, 80, Gun.Item.IsNone() ? FString(TEXT("empty")) : ItemSpec(Gun.Item).Name, bGoesHere || (!InHand && !Gun.Item.IsNone()), Fill, 0.85f))
		{
			if (bGoesHere)
			{
				FItemPlace From, To;
				From.Index = Held;
				To.Index = Place;
				Pack.ServerTransfer(From, To);
				Held = INDEX_NONE;
			}
			else
			{
				Held = Place;
				bHeldTurned = false;
			}
			return;
		}
	}
	if (InHand)
	{
		const Content::FItemSpec& Spec = ItemSpec(InHand->Item);
		if (Button(150, 466, 120, 32, TEXT("Drop")))
		{
			Pack.Drop(Held);
			Held = INDEX_NONE;
			return;
		}
		if (Button(278, 466, 120, 32, TEXT("Turn")))
		{
			Turn();
		}
		if (Button(406, 466, 120, 32, TEXT("Put back")))
		{
			Held = INDEX_NONE;
			return;
		}
		if (Spec.Holds > 0)
		{
			const TCHAR* Labels[] = { TEXT("Fill by hand"), TEXT("Take rounds out"), TEXT("Stop") };
			const int8 Ways[] = { 1, -1, 0 };
			const bool bCan[] = { InHand->Rounds < Spec.Holds, InHand->Rounds > 0, InHand->Filling != 0 };
			for (int32 i = 0; i < 3; ++i)
			{
				if (Button(150 + i * 146, 504, 138, 30, Labels[i], bCan[i], FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
				{
					Pack.ServerFill(Held, Ways[i]);
				}
			}
		}
		if (Spec.bDevice && !bHeldSlot && Button(150, 504, 248, 30, TEXT("Set up in front of you"), true, FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
		{
			Pack.ServerDeploy(Held);
			Held = INDEX_NONE;
			Close(); // stand still and watch
			return;
		}
		if (!InHand->Parts.IsEmpty())
		{
			FString Inside;
			for (const FOrganPart& Part : InHand->Parts)
			{
				Inside += FString::Printf(TEXT("%s%s %s"), Inside.IsEmpty() ? TEXT("") : TEXT(", "), *ItemSpec(Part.Item).Name, *PartStatus(Part));
			}
			Text(300, 511, Inside, Teal, 0.75f);
			if (!Spec.Limb && Button(150, 504, 140, 30, Spec.Cools > 0 ? TEXT("Take one out") : TEXT("Into cooler"), true, FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
			{
				Pack.Cooler(Held);
				Held = INDEX_NONE;
				return;
			}
		}
	}
	else
	{
		Text(150, 474, Pack.IsFilling() ? TEXT("Working on a magazine. Shooting, sprinting or treating stops it") : TEXT("Select an item to move, turn or drop it"), Pale * 0.7f, 0.85f);
	}

	Text(700, 126, TEXT("On the ground"), Teal);
	float Y = 150;
	const TArray<AItemPickup*> Ground = Pack.GetReachablePickups();
	AActor* Station = Pack.FindStation();
	// An unconscious soldier in front of you can be searched; at a machine, the machine comes first.
	AFlatlineCharacter* Body = Station ? nullptr : Me.GetCare()->FindPatient();
	Body = Body && (!Body->GetMedical()->IsConscious() || Body->IsAbsent()) ? Body : nullptr;
	ADevice* Device = Station || Body ? nullptr : Pack.FindDevice();
	if (Body != Pack.GetSearched().Body && GetWorld()->GetTimeSeconds() > NextSearch)
	{
		NextSearch = GetWorld()->GetTimeSeconds() + 1;
		Pack.ServerSearch(Body);
	}
	for (int32 i = 0; i < FMath::Min(Ground.Num(), Station || Body || Device ? 3 : 7); ++i, Y += 38)
	{
		if (Button(700, Y, 330, 32, FString::Printf(TEXT("Take  %s  %s"), *ItemSpec(Ground[i]->Stack.Item).Name, *StackStatus(Ground[i]->Stack))))
		{
			Pack.PickUp(Ground[i]);
		}
	}
	if (Ground.IsEmpty())
	{
		Text(700, Y + 6, TEXT("Nothing in reach"), Pale * 0.7f, 0.9f);
	}
	auto Refusal = [&](uint8 Side)
	{
		const FString Why = Pack.WhyNotBuy(Side, 0);
		const AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(Me.GetPlayerState());
		if (!Why.IsEmpty() && Player && Player->bCanStandIn && Player->Side == Side)
		{
			if (Button(880, 266, 266, 26, TEXT("Stand in as quartermaster"), true, FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
			{
				Pack.ServerStandIn();
			}
		}
		else if (!Why.IsEmpty())
		{
			Text(880, 272, Why, Amber, 0.8f);
		}
	};
	auto Price = [](uint8 Side, int32 Points) { return Side ? FString::Printf(TEXT("  %dp"), Points) : FString(); };
	if (Device)
	{
		const Content::FWeaponSpec* Gun = Device->GetGun();
		Text(700, 272, FString::Printf(TEXT("%s%s,  %d%% whole%s"), Device->bFixed ? TEXT("Base ") : TEXT(""), *ItemSpec(Device->Item).Name, Device->GetHealthPercent(), Gun ? *FString::Printf(TEXT(",  %d rounds"), Device->Rounds) : TEXT("")), Teal);
		if (Gun && Button(700, 298, 210, 32, FString::Printf(TEXT("Load %s"), *ItemSpec(Gun->Mag).Name), Pack.Count(Gun->Mag) > 0))
		{
			Pack.ServerLoad(Device);
		}
		if (!Device->bFixed && Button(918, 298, 210, 32, TEXT("Pack away"), !Device->bManned))
		{
			Pack.ServerPackUp(Device);
			Close();
			return;
		}
	}
	if (Body)
	{
		Text(700, 272, Body->IsAbsent() ? TEXT("Searching the disconnected soldier") : TEXT("Searching the unconscious soldier"), Teal);
		const FSearched& Found = Pack.GetSearched();
		int32 Row = 0;
		auto Offer = [&](const FPackItem& Item, uint8 Index)
		{
			if (Row < 30 && Button(700 + (Row % 3) * 149, 298 + (Row / 3) * 30, 144, 26, ItemSpec(Item.Item).Name + TEXT("  ") + StackStatus(Item), true, FLinearColor(0.045f, 0.075f, 0.09f), 0.68f))
			{
				Pack.TakeFrom(Body, Index);
			}
			++Row;
		};
		if (Found.Body == Body)
		{
			for (int32 i = 0; i < Found.Guns.Num(); ++i)
			{
				if (!Found.Guns[i].Item.IsNone()) Offer(Found.Guns[i], FItemPlace::Long + i);
			}
			for (int32 i = 0; i < Found.Items.Num(); ++i) Offer(Found.Items[i], i);
		}
		if (Row == 0)
		{
			Text(700, 304, Found.Body == Body ? TEXT("Nothing on them") : TEXT("..."), Pale * 0.7f, 0.9f);
		}
	}
	else if (const ABrainStorage* Storage = Cast<ABrainStorage>(Station))
	{
		Text(700, 272, TEXT("Brain storage"), Teal);
		if (Button(700, 298, 330, 32, TEXT("Store the brains you carry"), Pack.Count(TEXT("brain")) > 0))
		{
			Pack.ServerStoreBrains();
		}
		for (int32 i = 0; i < FMath::Min(Storage->Brains.Num(), 6); ++i)
		{
			const FOrganPart& Brain = Storage->Brains[i];
			const bool bReady = ABrainStorage::IsReady(Brain);
			if (Button(700, 340 + i * 38, 430, 32, FString::Printf(TEXT("%s  %s (%s)"), bReady ? TEXT("Take") : TEXT("Repairing"), Brain.Whose.IsEmpty() ? TEXT("unknown") : *Brain.Whose.Left(16), *PartStatus(Brain)), bReady))
			{
				Pack.ServerTakeBrain(i);
			}
		}
	}
	else if (const ASupplyCabinet* Cabinet = Cast<ASupplyCabinet>(Station))
	{
		Text(700, 272, Cabinet->Side ? TEXT("Supply machine") : TEXT("Supply machine (free on the range)"), Teal);
		Refusal(Cabinet->Side);
		const TCHAR* Shelves[] = { TEXT("Medical"), TEXT("Weapons"), TEXT("Body parts") };
		for (int32 Shelf = 0; Shelf < (Cabinet->Side ? 2 : 3); ++Shelf)
		{
			if (Button(700 + Shelf * 149, 298, 144, 26, Shelves[Shelf], true, Shelf == ShopShelf ? FLinearColor(0.1f, 0.2f, 0.17f) : FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
			{
				ShopShelf = Shelf;
			}
		}
		int32 i = 0;
		for (const auto& Item : Tables.Items)
		{
			const int32* Cost = Tables.Prices.Find(Item.Key);
			if (Item.Key == TEXT("brain") || (Cabinet->Side && !Cost) || (Item.Value.IsArms() ? 1 : Item.Value.IsPart() ? 2 : 0) != ShopShelf)
			{
				continue;
			}
			const FString Label = (Item.Value.Stack > 1 ? FString::Printf(TEXT("%s x%d"), *Item.Value.Name, Item.Value.Stack) : Item.Value.Name) + Price(Cabinet->Side, Cost ? *Cost : 0);
			if (Button(700 + (i % 3) * 149, 332 + (i / 3) * 30, 144, 26, Label, Pack.WhyNotBuy(Cabinet->Side, Cost ? *Cost : 0).IsEmpty(), FLinearColor(0.045f, 0.075f, 0.09f), 0.72f))
			{
				Pack.ServerTakeSupply(Item.Key);
			}
			++i;
		}
	}
	else if (AMachine* Machine = Cast<AMachine>(Station))
	{
		const bool bPrinter = Machine->Kind == EMachine::Printer;
		Text(700, 272, bPrinter ? TEXT("Organ printer") : TEXT("Body machine"), Teal);
		if (Machine->IsBusy())
		{
			const float Total = bPrinter ? Tables.PrintSeconds : Tables.BodySeconds;
			const FString What = bPrinter ? ItemSpec(Machine->Making).Name.ToLower() : FString(TEXT("a body"));
			Text(700, 304, FString::Printf(TEXT("Making %s   -   %d s left"), *What, FMath::CeilToInt(Machine->GetSecondsLeft())), Pale);
			Panel(700, 332, 430, 10, FLinearColor(0.05f, 0.08f, 0.09f));
			Panel(700, 332, 430 * (1 - Machine->GetSecondsLeft() / Total), 10, Teal);
		}
		else if (bPrinter)
		{
			Refusal(Machine->Side);
			int32 i = 0;
			for (const auto& Entry : Tables.Printed)
			{
				if (Button(700 + (i % 3) * 149, 298 + (i / 3) * 38, 144, 32, ItemSpec(Entry.Key).Name + Price(Machine->Side, Entry.Value), Pack.WhyNotBuy(Machine->Side, Entry.Value).IsEmpty(), FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
				{
					Pack.ServerOrder(Machine, Entry.Key);
				}
				++i;
			}
		}
		else
		{
			Refusal(Machine->Side);
			if (Button(700, 298, 330, 32, FString::Printf(TEXT("Grow a body (%.0f s)"), Tables.BodySeconds) + Price(Machine->Side, Tables.BodyPrice), Pack.WhyNotBuy(Machine->Side, Tables.BodyPrice).IsEmpty()))
			{
				Pack.ServerOrder(Machine, TEXT("body"));
			}
			Text(700, 340, TEXT("It comes without a brain"), Pale * 0.7f, 0.9f);
		}
	}
	Text(150, 548, Me.CanChooseRole() ? (Me.GetSide() ? TEXT("Choose your role for this round (replaces your pack)") : TEXT("Change role (replaces your pack)")) : Cast<AFlatlinePlayerState>(Me.GetPlayerState()) && Cast<AFlatlinePlayerState>(Me.GetPlayerState())->bJobChosen ? TEXT("Your role is set for this round") : TEXT("Choose your role at your own base"), Pale * 0.7f, 0.9f);
	for (int32 i = 0; Me.CanChooseRole() && i < Tables.Roles.Num(); ++i)
	{
		const AFlatlinePlayerState* Player = Cast<AFlatlinePlayerState>(Me.GetPlayerState());
		const bool bOpen = Me.GetSide() == 0 || (Player && Player->RolesOpen & (1 << i));
		if (Button(150 + i * 170, 574, 160, 34, Tables.Roles[i].Name + (bOpen ? TEXT("") : TEXT(" (full)")), bOpen && (i != Pack.GetRole() || Me.GetSide()), FLinearColor(0.045f, 0.075f, 0.09f), 0.8f))
		{
			Pack.ServerChooseRole(i);
		}
	}
}

void AFlatlineHUD::DrawOverlay(const AFlatlineCharacter& Character)
{
	const AFlatlineCharacter* Me = &Character;
	const float S = Canvas->SizeY / 720.f;
	UFont* Font = GEngine->GetMediumFont();
	const UMedicalComponent* Medical = Me->GetMedical();
	const UWeaponComponent* Weapon = Me->GetWeapon();

	const UOperatorComponent* Remote = UOperatorComponent::Of(Me->GetPlayerState());
	if (Remote && IsValid(Remote->GetUsing()))
	{
		const bool bGun = Remote->GetUsing()->GetGun() != nullptr;
		if (Medical->IsConscious()) DrawDevice(*Remote, TEXT("Your body stands beside it, unprotected"), bGun ? TEXT("Click  fire     R  load     T or walk  leave") : TEXT("T or walk  leave"));
		else DrawDevice(*Remote, Medical->GetVitals().bSedated ? TEXT("You are under anaesthetic") : TEXT("You are unconscious"), bGun ? TEXT("Click  fire     T  next") : TEXT("T  next"));
	}
	else if (!Medical->IsConscious())
	{
		const AFlatlineCharacter* Watched = Me->GetWatched();
		const FString Who = Watched && Watched->GetPlayerState() ? Watched->GetPlayerState()->GetPlayerName() : FString(TEXT("a soldier"));
		Panel(390, 606, 500, 78, FLinearColor(0.012f, 0.02f, 0.025f, 0.85f));
		Text(410, 618, Medical->GetVitals().bSedated ? TEXT("You are under anaesthetic") : TEXT("You are unconscious"), Pale, 1.1f);
		Text(410, 650, Watched ? FString::Printf(TEXT("Watching %s     Click  next     T  turrets and cameras"), *Who) : FString(TEXT("Click  watch someone else     T  turrets and cameras")), Pale * 0.8f, 0.9f);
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
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			const FVector Over = It->GetPose().Feet + FVector(0, 0, It->GetPose().Stature + 25);
			const FVector At = Project(Over);
			if (It->IsAbsent() && At.Z > 0 && Page == EPage::None && FVector::Dist(Over, Me->GetEyeLocation()) < 2500)
			{
				DrawText(It->GetAbsentName() + TEXT(" - disconnected"), Pale * 0.8f, At.X - 60 * Unit, At.Y, Font, 0.85f * Unit);
			}
		}
		if (const double Left = Me->GetPack()->GetWorkLeft(); Left > 0)
		{
			Text(520, 560, FString::Printf(TEXT("Working...  %.1f s   -   keep still"), Left), Teal, 1.f);
		}
		else if (!Me->GetPack()->GetNote().IsEmpty())
		{
			Text(520, 560, Me->GetPack()->GetNote(), Amber, 1.f);
		}
		else if (const ADevice* Near = Page == EPage::None ? Me->GetPack()->FindDevice() : nullptr)
		{
			Text(520, 560, FString::Printf(TEXT("T  use the %s%s"), *Content::GetMedicalTables()->Items.FindChecked(Near->Item).Name.ToLower(), Near->bManned ? TEXT(" (someone is using it)") : TEXT("")), Pale * 0.9f, 0.95f);
		}
		if (Weapon->GetIndex() == INDEX_NONE)
		{
			DrawText(TEXT("Empty hands"), Pale * 0.7f, 24 * S, Canvas->SizeY - 40 * S, Font, S);
		}
		else
		{
			const FPackItem& Gun = Weapon->GetGun();
			const Content::FWeaponSpec& Spec = Weapon->GetSpec();
			int32 Mags = 0;
			for (const FPackItem& Item : Me->GetPack()->GetItems())
			{
				Mags += Item.Item == Spec.Mag && Item.Rounds > 0;
			}
			const FString State = Weapon->IsReloading() ? FString(TEXT("reloading")) : Weapon->KnowsRounds() ? FString::Printf(TEXT("%d of %d in the magazine%s"), Gun.Rounds, Spec.Magazine, Gun.bChambered ? TEXT(", one in the chamber") : TEXT(""))
				: Weapon->IsChecking() ? FString(TEXT("checking the magazine")) : Gun.bChambered ? FString() : Gun.Rounds ? FString(TEXT("EMPTY - F to chamber")) : FString(TEXT("EMPTY - R to reload"));
			DrawText(FString::Printf(TEXT("%s   %d spare mag%s   %s"), *Spec.Name, Mags, Mags == 1 ? TEXT("") : TEXT("s"), *State), Pale, 24 * S, Canvas->SizeY - 40 * S, Font, S);
		}
		// Being treated is something you feel, whoever is doing it.
		for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != Me && It->GetCare()->GetJob().Patient == Me)
			{
				DrawText(FString::Printf(TEXT("Someone is treating you: %s"), *Content::GetMedicalTables()->Care[It->GetCare()->GetJob().Action].Name), Teal, 24 * S, Canvas->SizeY - 88 * S, Font, S);
			}
		}
		const FString Hint = Me->GetHaul()->IsHauling() ? (Me->GetHaul()->FindFreeTable() ? TEXT("G  lay on the table") : TEXT("G  let go")) : Me->GetHaul()->GetTable() ? TEXT("On the operating table - act to get up") : Me->GetHaul()->GetBearer() ? (Me->GetMedical()->IsConscious() ? TEXT("You are being moved - act to get free") : TEXT("")) : !IsMenuOpen() && Me->GetCare()->FindPatient()
			? TEXT("M  examine     G  drag     H  carry") : !IsMenuOpen() && Me->GetPack()->FindStation() ? TEXT("I  use this machine") : !IsMenuOpen() && Me->GetHaul()->FindFreeTable() ? TEXT("G  lie down on the table") : TEXT("");
		DrawText(Hint, Pale, Canvas->SizeX * 0.5f - 90 * S, Canvas->SizeY * 0.72f, Font, S);
		if (Me->GetFlatlineMovement()->IsStandBlocked())
		{
			DrawText(TEXT("No room to stand"), Pale, 24 * S, Canvas->SizeY - 64 * S, Font, S);
		}
	}

	if (Weapon->bShowDetails)
	{
		static const TCHAR* Conditions[] = { TEXT("healthy"), TEXT("impaired"), TEXT("delirious"), TEXT("unconscious"), TEXT("arrest"), TEXT("unviable body") };
		const FOwnVitals& V = Medical->GetVitals();
		DrawText(FString::Printf(TEXT("[dev] %s\nblood %d ml, losing %d ml/min\nOXY %d   stamina %d   arms %d   leg damage %d%%   pain %d (%s)\nrevival window %d s\nspeed %.0f cm/s   ping %.0f ms"),
			Conditions[FMath::Min<int32>(V.Condition, UE_ARRAY_COUNT(Conditions) - 1)], V.BloodMl, V.BleedMlMin, V.Oxygen, V.Stamina, V.Arms, V.LegLoad, V.Pain, *V.GetPainTier().Name, V.WindowSec,
			Me->GetVelocity().Size2D(), Me->GetPlayerState() ? Me->GetPlayerState()->GetPingInMilliseconds() : 0.f), Pale, 24 * S, 24 * S, Font, S);
	}
}
