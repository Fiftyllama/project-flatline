#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Patient.h"
#include "PackComponent.generated.h"

/** An organ or limb outside a body. */
USTRUCT()
struct FOrganPart
{
	GENERATED_BODY()

	UPROPERTY() FName Item;
	UPROPERTY() float Damage = 0;
	// Limbs only
	UPROPERTY() float Burn = 0;
	UPROPERTY() float Bone = 0;
	UPROPERTY() bool bBroken = false;
	// Brains only: whose it is, and that player while they are out of a body (server; null for a training casualty)
	UPROPERTY() FString Whose;
	UPROPERTY() TObjectPtr<class ABrainView> Mind;

	static FOrganPart FromLimb(FName Item, const Flatline::Medical::FLimbState& Limb);
	Flatline::Medical::FLimbState ToLimb() const { return { Damage, Burn, Bone, bBroken }; }
};

/** A stack of one item kind, wherever it is: in a pack or on the ground. */
USTRUCT()
struct FPackItem
{
	GENERATED_BODY()

	UPROPERTY() FName Item;
	UPROPERTY() uint8 Count = 0;
	UPROPERTY() int8 X = 0;
	UPROPERTY() int8 Y = 0;
	UPROPERTY() bool bTurned = false;
	/** An organ item holds itself; a cooler holds what is in it. */
	UPROPERTY() TArray<FOrganPart> Parts;

	/** Organs spoil unless they are in a cooler. */
	void Decay(double Seconds);

	FIntRect GetArea() const;
};

/** Grid rules, independent of networking and UI. */
struct FLATLINE_API FPackGrid
{
	/** Index of the item covering a cell, or INDEX_NONE. */
	static int32 At(const TArray<FPackItem>& Items, FIntPoint Cell);
	static bool Fits(const TArray<FPackItem>& Items, const FPackItem& Item, int32 Ignore = INDEX_NONE);
	/** Tops up stacks, then takes free places, turning items if needed. Returns how many did not fit. */
	static int32 Add(TArray<FPackItem>& Items, FName Item, int32 Count);
	static bool Take(TArray<FPackItem>& Items, FName Item);
	/** Finds a free place for a whole stack as it is, contents included. */
	static bool Place(TArray<FPackItem>& Items, FPackItem New);
	/** Into a cooler with room, otherwise loose. False if neither. */
	static bool StoreOrgan(TArray<FPackItem>& Items, const FOrganPart& Part);
	/** The freshest organ of a kind, loose or cooled, or null. */
	static const FOrganPart* Freshest(const TArray<FPackItem>& Items, FName Item);
	static bool TakeOrgan(TArray<FPackItem>& Items, FName Item, FOrganPart& OutPart);
	static int32 Count(const TArray<FPackItem>& Items, FName Item);
};

/** A stack lying in the world. */
UCLASS()
class FLATLINE_API AItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AItemPickup();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) FPackItem Stack;

private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mesh;
};

/** What a soldier carries. The server owns it; only the owner sees the contents. */
UCLASS()
class FLATLINE_API UPackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPackComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	const TArray<FPackItem>& GetItems() const { return Items; }
	int32 Count(FName Item) const { return FPackGrid::Count(Items, Item); }
	/** What a care action can use: the pack, and for limbs also the ground in reach. */
	int32 CountUsable(FName Item) const;
	const FOrganPart* FindPart(FName Item) const;
	int32 GetRole() const { return Role; }
	int32 GetTier() const;
	TArray<AItemPickup*> GetReachablePickups() const;
	class ASupplyCabinet* FindCabinet() const;
	bool IsAtCabinet() const { return FindCabinet() != nullptr; }
	/** The closest thing in reach that has its own panel: supply machine, brain storage, printer or body machine. */
	AActor* FindStation() const;
	/** Why this soldier cannot buy something at that price from this side's machine, or empty. */
	FString WhyNotBuy(uint8 MachineSide, int32 Price) const;
	/** Brain storage in reach, or null. */
	class ABrainStorage* FindStorage() const;

	/** Server only. */
	bool Take(FName Item) { return FPackGrid::Take(Items, Item); }
	void Restock();
	void SetRole(uint8 NewRole) { Role = NewRole; }
	void Clear() { Items.Reset(); }
	/** A player's brain is never deleted with the pack around it. */
	void DropMinds();
	/** Cooler, then pack, then the ground. */
	void ReceiveOrgan(const FOrganPart& Part);
	/** From the pack, else from the ground in reach. */
	bool TakeLimb(FName Item, FOrganPart& OutPart);
	/** On the ground in front. */
	void DropPart(const FOrganPart& Part);
	/** On the ground beside the body, for a severed limb: a lying body would hide it. */
	void DropBeside(const FOrganPart& Part, bool bRight);
	bool TakeOrgan(FName Item, FOrganPart& OutPart) { return FPackGrid::TakeOrgan(Items, Item, OutPart); }

	UFUNCTION(Server, Reliable) void ServerMove(uint8 Index, int8 X, int8 Y, bool bTurned);
	UFUNCTION(Server, Reliable) void ServerDrop(uint8 Index);
	UFUNCTION(Server, Reliable) void ServerPickUp(AItemPickup* Pickup);
	/** A loose organ goes into a cooler; a cooler gives up the last organ put in. */
	UFUNCTION(Server, Reliable) void ServerCooler(uint8 Index);
	/** At one of the side's machines: stand in for a missing quartermaster. */
	UFUNCTION(Server, Reliable) void ServerStandIn();
	/** Starts the printer or the body machine. */
	UFUNCTION(Server, Reliable) void ServerOrder(class AMachine* Machine, FName Item);
	/** One stack from a supply cabinet in reach. */
	UFUNCTION(Server, Reliable) void ServerTakeSupply(FName Item);
	/** Every brain carried goes into the storage in reach. */
	UFUNCTION(Server, Reliable) void ServerStoreBrains();
	UFUNCTION(Server, Reliable) void ServerTakeBrain(uint8 Index);
	/** Training range only: change role and get that role's kit. */
	UFUNCTION(Server, Reliable) void ServerChooseRole(uint8 NewRole);

private:
	void Drop(const FPackItem& Stack, FVector Offset = FVector::ZeroVector);
	bool CanHandleItems() const;
	bool CanReach(const AItemPickup* Pickup) const;

	UPROPERTY(Replicated) TArray<FPackItem> Items;
	UPROPERTY(Replicated) uint8 Role = 0;
};
