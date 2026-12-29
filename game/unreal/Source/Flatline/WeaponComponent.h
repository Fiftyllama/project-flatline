#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MedicalTables.h"
#include "WeaponComponent.generated.h"

class AFlatlineCharacter;
class UCameraComponent;
class UStaticMeshComponent;

UENUM()
enum class EHandling : uint8 { None, Reload, Bolt };

/** What the hands are doing with the gun, for everyone to see. */
USTRUCT()
struct FHandling
{
	GENERATED_BODY()

	UPROPERTY() EHandling Kind = EHandling::None;
	UPROPERTY() double StartedAt = 0; // server time
	UPROPERTY() float Seconds = 0;
};

/**
 * Using the gun in the weapon slot in hand (UPackComponent holds the guns). The owning client runs its own copy for instant response;
 * the server owns the truth, rewinds targets to what the shooter saw and decides every hit.
 */
UCLASS()
class FLATLINE_API UWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void BuildViewModel(UCameraComponent* Camera);

	// Local player actions
	void SetTrigger(bool bDown);
	void Reload();
	/** The reload button: a tap reloads on release, a long hold looks at the magazine instead. */
	void HoldReload(bool bDown);
	/** The magazine was looked at just now, so its exact count is known. */
	bool KnowsRounds() const { return Now() < KnownUntil; }
	bool IsChecking() const { return ReloadHeld > 0 && Now() > ReloadHeld + TapSec; }
	void Cycle();
	/** 0 long gun, 1 sidearm. */
	void Select(int32 NewSlot);
	bool bFocus = false;
	bool bShowDetails = false;

	/** Visual shake of the held weapon when struck. */
	void Jolt();
	/** A short knock of the view with every shot, in degrees: pitch, yaw, roll. Looks only; the aim does not move. */
	FVector GetPunch() const { return Punch.At; }
	/** Where the own gun's muzzle is on screen. */
	FVector GetMuzzle() const;
	/** Server only. */
	void ResetWeapons();

	/** Server only: puts that slot in hand. */
	void Hold(int32 NewSlot);
	int32 GetSlot() const { return Slot; }
	/** Which weapon is in hand, or INDEX_NONE for empty hands. */
	int32 GetIndex() const;
	/** Harmless blanks with empty hands. */
	const Flatline::Content::FWeaponSpec& GetSpec() const;
	const struct FPackItem& GetGun() const;
	bool IsReloading() const;
	const FHandling& GetHandling() const { return Handling; }
	/** Not carrying, treating or collapsed; a drag leaves one hand for a pistol. */
	bool HandsFree() const;
	/** 1 just after a confirmed hit, fading to 0. */
	float GetConfirm() const { return Confirm; }

private:
	friend class ULoadTest;
	double Now() const;
	void Fire();
	/** Rules shared by client prediction and the server. Updates the feed and the timer when it returns true. */
	bool Consume(double Slack);
	void BeginReload();
	bool CanUse() const;
	/** Server time of what this client is aiming at. */
	double GetSeenTime(const FVector& Origin, const FVector& Direction) const;
	/** The client guessed wrong: sends it the truth and clears its timers. */
	void Sync();
	struct FPackItem& EditGun();
	static constexpr double TapSec = 0.35; // a longer press is a hold
	static constexpr double LookSec = 1.2; // held this long, the count is seen
	static constexpr double KnowSec = 4;   // and stays on screen
	AFlatlineCharacter* GetCharacter() const;

	UFUNCTION(Server, Reliable) void ServerFire(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double SeenTime);
	UFUNCTION(Server, Reliable) void ServerReload();
	UFUNCTION(Server, Reliable) void ServerCycle();
	UFUNCTION(Server, Reliable) void ServerSelect(uint8 NewSlot);
	UFUNCTION(Client, Reliable) void ClientSync(uint8 NewSlot);
	UFUNCTION(Client, Reliable) void ClientConfirmHit();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction);

	uint8 Slot = 0;
	/** For everyone else: the weapon in hand, 255 for none. */
	UPROPERTY(Replicated) uint8 Shown = 255;
	UPROPERTY(Replicated) FHandling Handling;
	void Handle(EHandling Kind, double Seconds);
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ViewParts;

	double ReadyTime = 0;
	double ReloadDone = 0;
	double ReloadHeld = 0;
	double KnownUntil = 0;
	bool bTrigger = false;
	float Focus = 0;

	// How the own gun moves on screen
	struct FSpring
	{
		FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector;
		void Step(float DeltaTime, float Stiffness, float Damping);
	};
	void Recoil(float Strength);
	void ShowShot();
	void EjectCase();
	void ShowView(float DeltaTime);
	FSpring Push, Twist, Punch;
	double ReloadBegan = 0;
	double BoltAt = -10;
	float LastChange = 1;
	float Raised = 0;
	bool bEjected = true;
	int32 ViewIndex = INDEX_NONE;
	FVector2D Lag = FVector2D::ZeroVector;
	FRotator LastView = FRotator::ZeroRotator;
	float Confirm = 0;
	float Stride = 0;
};
