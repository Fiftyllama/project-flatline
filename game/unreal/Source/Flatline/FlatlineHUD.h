#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "FlatlineHUD.generated.h"

class AFlatlineCharacter;

/** Shared by the HUD and the front menu. */
namespace Flatline
{
	inline const FLinearColor Pale(0.86f, 0.84f, 0.76f);
	inline const FLinearColor Teal(0.25f, 0.8f, 0.65f);
	inline const FLinearColor Amber(0.95f, 0.65f, 0.25f);
}

/**
 * Greybox overlay and menus. Menus are drawn and handled in one pass each frame, so every button works the same
 * with a mouse and with a gamepad or arrow keys. The world keeps running behind them.
 */
UCLASS()
class FLATLINE_API AFlatlineHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	virtual void BeginPlay() override;

	enum class EPage : uint8 { None, Medical, Pack, Map, Main, Join, Host, Settings, Pause }; // from Main on: the front menu
	enum class EField : uint8 { Address, Password, HostPassword, Name, None };

	bool IsMenuOpen() const { return Page != EPage::None; }
	/** Main menu, joining, hosting, settings or pause: works without a body and takes every key (FrontMenu.cpp). */
	bool IsFrontOpen() const;
	/** A key for the front menu, or the one that opens it. False if the game should have it. */
	bool FrontKey(const FKey& Key, EInputEvent Event);
	bool TypeChar(TCHAR Letter);
	void OpenFront(EPage NewPage);
	EPage GetPage() const { return Page; }
	/** Examines whoever is in front of you, or yourself. */
	void OpenMedical();
	void OpenPack();
	void Close();

	// Input while open
	void Navigate(int32 X, int32 Y);
	void Accept() { bAccept = true; }
	void Click() { bClick = true; }
	/** Turns a held item. */
	void Turn();
	/** M closes; on a gamepad the same button is D-pad down. */
	void MedicalButton();
	void PackButton();
	void MapButton();

private:
	void BeginMenu();
	void EndMenu();
	void DrawFront();
	void DrawSettings();
	void DrawRate();
	void DrawKeypad();
	void FrontBack();
	bool IsMenuWorld() const;
	/** A labelled value with arrows on both sides. Way becomes -1 or 1 when one is pressed. */
	bool Choice(float Y, const FString& Label, int32& Way, const FString& Value, bool bEnabled = true);
	void Field(float Y, const FString& Label, EField Which, const FString& Hint);
	static FString& FieldText(EField Field);

	void OpenPage(EPage NewPage);
	void DrawOverlay(const AFlatlineCharacter& Me);
	/** Looking through a turret or camera. */
	void DrawDevice(const class UOperatorComponent& Remote, const FString& Who, const FString& Keys);
	void DrawPain(const AFlatlineCharacter& Me);
	void DrawMedical(AFlatlineCharacter& Me);
	void DrawPack(AFlatlineCharacter& Me);
	/** The squad leader's: their squad, bases and resource points. */
	void DrawMap(const AFlatlineCharacter& Me);
	void DrawTabs();
	void DrawRound();
	void DrawFriend(const AFlatlineCharacter& Me);
	void DrawBrain(const class ABrainView& Me);

	/** Coordinates in a centred 1280 x 720 space. Returns true when pressed this frame. */
	bool Button(float X, float Y, float Width, float Height, const FString& Label, bool bEnabled = true, FLinearColor Fill = FLinearColor(0.045f, 0.075f, 0.09f), float TextScale = 1);
	void Text(float X, float Y, const FString& Line, FLinearColor Color = FLinearColor(0.86f, 0.84f, 0.76f), float TextScale = 1);
	void Panel(float X, float Y, float Width, float Height, FLinearColor Color);
	FVector2D ToScreen(float X, float Y) const;

	UPROPERTY() TObjectPtr<class UTexture2D> PainEdge;

	EPage Page = EPage::None;
	TArray<FBox2D> Rects;     // this frame's enabled buttons, for navigation
	TArray<FBox2D> LastRects;
	int32 Focus = 0;
	bool bPad = false;        // last input was navigation rather than the mouse
	bool bAccept = false;
	bool bClick = false;
	FVector2D Mouse = FVector2D::ZeroVector;
	float Unit = 1;

	uint8 Region = 255;       // 255: all
	int32 FirstWound = 0;
	int32 Held = INDEX_NONE;
	bool bHeldTurned = false;
	int32 ShopShelf = 0;
	double NextSearch = 0;
	double Opened = 0;

	EField Editing = EField::None;
	bool bSubmit = false;
	bool bEditNext = false;
	int32 HostMap = 0;
	int32 HostSize = 20;
	FString OwnAddress;
};
