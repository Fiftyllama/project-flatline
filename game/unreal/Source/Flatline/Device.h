#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "MedicalTables.h"
#include "PackComponent.h"
#include "Device.generated.h"

class APlayerState;
class UOperatorComponent;

/** A turret or camera that has been set up. It does nothing by itself: a player controls it through their UOperatorComponent. */
UCLASS()
class FLATLINE_API ADevice : public AActor
{
	GENERATED_BODY()

public:
	ADevice();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Stack: the item it was, with its rounds and wear. */
	static ADevice* Place(UWorld& World, const FPackItem& Stack, uint8 Side, const FVector& Ground, double Yaw, bool bFixed);
	/** Server only: the item it becomes when packed away. */
	FPackItem ToItem() const;

	const Flatline::Content::FDeviceSpec& GetSpec() const;
	/** The gun it fires, or null for a camera. */
	const Flatline::Content::FWeaponSpec* GetGun() const;
	FVector GetEye() const;
	/** Yaw and pitch from straight ahead, within what it can turn. */
	FVector2f Clamp(FVector2f Turn) const;
	FVector2f TurnTo(const FVector& Direction) const;
	FVector DirectionOf(FVector2f Turn) const;
	int32 GetHealthPercent() const;

	/** Server only. */
	void TakeShot(double Damage);
	/** OnHit: called if and when the bullet strikes someone. */
	bool Fire(const FVector& Direction, double SeenTime, TFunction<void()> OnHit);

	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantizeNormal Direction);
	/** Flash, sound and flying bullet on this machine. bOwn: this player operates it. */
	void ShowShot(const FVector& Direction, bool bOwn);

	UPROPERTY(Replicated) FName Item;
	UPROPERTY(Replicated) uint8 Side = 0;
	UPROPERTY(Replicated) bool bFixed = false; // part of a main base: cannot be packed away
	UPROPERTY(Replicated) uint8 Rounds = 0;
	UPROPERTY(Replicated) bool bMag = false;
	UPROPERTY(Replicated) float Health = 0;
	UPROPERTY(Replicated) FVector2f Aim = FVector2f::ZeroVector;
	UPROPERTY(Replicated) bool bManned = false; // turrets take one operator; any number may look through a camera

	/** Server only. */
	TWeakObjectPtr<UOperatorComponent> Operator;
	double ReadyAt = 0;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Post;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Head;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Barrel;
};

/**
 * Remote control. Lives on the player state, so it follows the player through every body they have or lose:
 * an awake soldier controls what they stand beside, an unconscious one or a brain in storage anything of their side.
 */
UCLASS()
class FLATLINE_API UOperatorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOperatorComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static UOperatorComponent* Of(const APlayerState* Player);
	/** Of whoever plays on this machine, or null. */
	static UOperatorComponent* Local(const UWorld& World);

	ADevice* GetUsing() const { return Using; }
	FVector2f GetTurn() const { return Turn; }
	float GetConfirm() const { return Confirm; }
	/** Why this player cannot control it now; empty if they can. */
	FString WhyNot(const ADevice& Device) const;

	// Local player actions
	void Look(FVector2D Degrees);
	void AimAt(const FVector& Point);
	void SetTrigger(bool bDown) { bTrigger = bDown; }
	void Leave();

	/** Null: let go. */
	UFUNCTION(Server, Reliable) void ServerUse(ADevice* Device);
	/** The side's next device, and after the last one back to the own view. */
	UFUNCTION(Server, Reliable) void ServerNext();

private:
	UFUNCTION(Server, Unreliable) void ServerAim(FVector2f NewTurn);
	UFUNCTION(Server, Reliable) void ServerFire(FVector2f NewTurn, double SeenTime);
	UFUNCTION(Client, Reliable) void ClientUsing(ADevice* Device);
	UFUNCTION(Client, Reliable) void ClientConfirmHit();
	void Take(ADevice* Device);
	void Release();
	void NoteActive() const;
	APlayerController* GetPlayer() const;
	bool IsAwake() const;

	UPROPERTY() TObjectPtr<ADevice> Using;
	FVector2f Turn = FVector2f::ZeroVector;
	FVector2f Sent = FVector2f::ZeroVector;
	bool bTookAwake = false; // server: waking up or passing out ends it
	bool bTrigger = false;
	bool bPulled = false;
	double NextShot = 0;
	double NextAim = 0;
	float Confirm = 0;
};
