#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MedicalTables.h"
#include "WeaponComponent.generated.h"

class AFlatlineCharacter;
class UCameraComponent;
class UStaticMeshComponent;

USTRUCT()
struct FWeaponFeed
{
	GENERATED_BODY()

	UPROPERTY() uint8 Rounds = 0;
	UPROPERTY() uint8 Spare = 0;
	UPROPERTY() bool bChambered = true;

	bool Chamber();
};

/**
 * Magazine and chamber state plus firing. The owning client runs the same state for instant response;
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
	void Cycle();
	void Select(int32 NewIndex);
	bool bFocus = false;
	bool bShowDetails = false;

	/** Visual shake of the held weapon when struck. */
	void Jolt() { Kick = 1.6f; }
	/** Server only. */
	void ResetWeapons();

	int32 GetIndex() const { return Index; }
	const Flatline::Content::FWeaponSpec& GetSpec() const;
	/** Empty until play begins: on joining, the HUD can draw before that. */
	const FWeaponFeed& GetFeed() const { static const FWeaponFeed Empty; return Feeds.IsValidIndex(Index) ? Feeds[Index] : Empty; }
	bool IsReloading() const;
	/** Not carrying, treating or collapsed; a drag leaves one hand for a pistol. */
	bool HandsFree() const;
	/** 1 just after a confirmed hit, fading to 0. */
	float GetConfirm() const { return Confirm; }

private:
	friend class ULoadTest;
	void Fire();
	/** Rules shared by client prediction and the server. Updates the feed and the timer when it returns true. */
	bool Consume(double Slack);
	void BeginReload();
	bool CanUse() const;
	double Now() const;
	/** Server time of what this client is aiming at. */
	double GetSeenTime(const FVector& Origin, const FVector& Direction) const;
	void Resolve(const FVector& Origin, const FVector& Direction, double SeenTime);
	void Sync() { ClientSync(Index, Feeds); }
	AFlatlineCharacter* GetCharacter() const;

	UFUNCTION(Server, Reliable) void ServerFire(uint8 Weapon, FVector_NetQuantize100 Origin, FVector_NetQuantizeNormal Direction, double SeenTime);
	UFUNCTION(Server, Reliable) void ServerReload();
	UFUNCTION(Server, Reliable) void ServerCycle();
	UFUNCTION(Server, Reliable) void ServerSelect(uint8 NewIndex);
	UFUNCTION(Client, Reliable) void ClientSync(uint8 NewIndex, const TArray<FWeaponFeed>& NewFeeds);
	UFUNCTION(Client, Reliable) void ClientConfirmHit();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(uint8 Weapon, FVector_NetQuantize Start, FVector_NetQuantize End, bool bSurface, AFlatlineCharacter* Victim);

	UPROPERTY(Replicated) uint8 Index = 0;
	UPROPERTY() TArray<FWeaponFeed> Feeds;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ViewParts;

	double ReadyTime = 0;
	double ReloadDone = 0;
	bool bTrigger = false;
	float Focus = 0;
	float Kick = 0;
	float Confirm = 0;
	float Stride = 0;
};
