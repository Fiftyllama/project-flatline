#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "PackComponent.h"
#include "Brain.generated.h"

class AFlatlineCharacter;

UENUM()
enum class EBrainPlace : uint8 { Lost, Carried, Ground, Storage };

/**
 * What a player is while their brain is out of a body (medical-system-v1.md 2.5: the session follows the brain).
 * The brain item points here, so whoever holds the item holds the player. They spectate until it is put into a body.
 */
UCLASS()
class FLATLINE_API ABrainView : public APawn
{
	GENERATED_BODY()

public:
	ABrainView();
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only: the item for a brain just taken out of this body. Its player, if any, leaves with it. */
	static FOrganPart Extract(AFlatlineCharacter& Body, float Damage);
	/** Server only: this player wakes up in that body. */
	void Enter(AFlatlineCharacter& Body);

	/** The spectator camera: circles the focus with the viewer's own look direction. Also used while unconscious. */
	static void Orbit(const UWorld& World, const AActor* Subject, const FVector& Focus, const FRotator& View, FMinimalViewInfo& Out);

	EBrainPlace GetPlace() const { return Place; }
	bool IsCooled() const { return bCooled; }
	float GetDamage() const { return Damage; }
	const AActor* GetWatching() const { return Watching; }
	bool IsWatchingBrain() const { return Watching == Holder; }

	/** Joined after the round had begun: the base is to make them a body. */
	bool IsNewcomer() const { return bNewcomer; }
	/** Server only: a new player's brain, put into their base's storage. */
	static void Join(APlayerController& Player, class ABrainStorage& Storage);
	/** Server only: its player lost the connection. */
	FString AbsentName, AbsentToken;
	uint8 AbsentSquad = 0;

	/** Watch the next conscious soldier, or the brain again. */
	UFUNCTION(Server, Reliable) void ServerNext();
	/** Training range only: back into a whole body. */
	UFUNCTION(Server, Reliable) void ServerNewBody();

private:
	void Locate();
	FVector GetFocus() const;
	void LookX(float Value);
	void LookY(float Value);
	void Press();
	void Unpress();
	void NextDevice();

	UPROPERTY() TObjectPtr<AFlatlineCharacter> Home;
	UPROPERTY() TObjectPtr<AActor> Chosen; // null: follow the brain
	UPROPERTY(Replicated) TObjectPtr<AActor> Holder;
	UPROPERTY(Replicated) TObjectPtr<AActor> Watching;
	UPROPERTY(Replicated) EBrainPlace Place = EBrainPlace::Ground;
	UPROPERTY(Replicated) bool bCooled = false;
	UPROPERTY(Replicated) float Damage = 0;
	UPROPERTY(Replicated) bool bNewcomer = false;
	double NextLocate = 0;
};

/** At the main base. Slowly repairs the brains in it and hands one back once it is no longer impaired. */
UCLASS()
class FLATLINE_API ABrainStorage : public AActor
{
	GENERATED_BODY()

public:
	ABrainStorage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static void Repair(FOrganPart& Brain, double Seconds);
	static bool IsReady(const FOrganPart& Brain);

	UPROPERTY(Replicated) TArray<FOrganPart> Brains;
	/** The one in this side's base. */
	static ABrainStorage* Find(const UWorld& World, uint8 Side);

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};
