#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Patient.h"
#include "PackComponent.generated.h"

class AFlatlineCharacter;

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
	/** Magazines: rounds in it. Guns: rounds in the loaded magazine, not counting the chamber. */
	UPROPERTY() uint8 Rounds = 0;
	// Guns only
	UPROPERTY() bool bMag = false; // a magazine is in
	UPROPERTY() bool bChambered = false;
	/** Magazines: 1 while being filled by hand, -1 while being emptied. */
	UPROPERTY() int8 Filling = 0;
	/** Turrets and cameras: percent broken. */
	UPROPERTY() uint8 Wear = 0;

	/** As it comes from the store: magazines full, guns loaded. */
	static FPackItem Make(FName Item, int32 Count = 1);
	/** A round from the magazine into the chamber. */
	bool Chamber();

	/** Organs spoil unless they are in a cooler. */
	void Decay(double Seconds);

	FIntRect GetArea() const;
};

/** One end of a move: a place in someone's pack, one of their weapon slots, or the ground. */
USTRUCT()
struct FItemPlace
{
	GENERATED_BODY()

	static constexpr uint8 Long = 250, Sidearm = 251, Ground = 254, Anywhere = 255;

	/** Whose pack, or the item on the ground. Null: your own. */
	UPROPERTY() TObjectPtr<AActor> Holder;
	/** From: a stack or a slot. To: a slot, Ground, or Anywhere (at X, Y if those are set). */
	UPROPERTY() uint8 Index = Anywhere;
	UPROPERTY() int8 X = -1;
	UPROPERTY() int8 Y = -1;
	UPROPERTY() bool bTurned = false;
	/** From: one of the things inside that stack instead of the stack itself. */
	UPROPERTY() int8 Part = -1;

	bool IsSlot() const { return Index == Long || Index == Sidearm; }
};

/** Someone else's belongings, as the one searching them sees them. */
USTRUCT()
struct FSearched
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<class AFlatlineCharacter> Body;
	UPROPERTY() TArray<FPackItem> Items;
	UPROPERTY() TArray<FPackItem> Guns;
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
	/** Puts a stack wherever it fits, contents included. What did not fit stays in Stack; Count 0 when all of it did. */
	static void Put(TArray<FPackItem>& Items, FPackItem& Stack);
	/** The same onto one cell: joins a stack of its kind, goes into a cooler, or takes the free place. */
	static void PutAt(TArray<FPackItem>& Items, FPackItem& Stack, FIntPoint Cell, bool bTurned);
	/** The fullest magazine of a kind that has rounds, or INDEX_NONE. */
	static int32 BestMag(const TArray<FPackItem>& Items, FName Mag);
	/** One round into the magazine from the pack's loose rounds, else its round packs. False if full or none left. */
	static bool FillOne(TArray<FPackItem>& Items);
	/** One round out of the magazine into the pack. False if empty or no room. */
	static bool EmptyOne(TArray<FPackItem>& Items);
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
	/** Weapon slots: long gun, sidearm. No item: empty. The owner's client runs its own copy so shooting feels instant. */
	const FPackItem& GetGun(int32 Slot) const { return Guns[Slot]; }
	FPackItem& EditGun(int32 Slot) { return Guns[Slot]; }
	/** Swaps the fullest magazine in. A client changes only its copy of the gun; the pack follows from the server. */
	bool SwapMag(int32 Slot);
	const FSearched& GetSearched() const { return Searched; }
	bool IsFilling() const { return Items.ContainsByPredicate([](const FPackItem& Entry) { return Entry.Filling != 0; }); }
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
	void Clear();
	/** A loaded gun straight into its slot and in hand. */
	void Equip(FName Gun);
	/** Slot, pack or ground, whatever has room first. */
	void Receive(FPackItem Stack);
	void StopFilling();
	/** Sends the owner the true state of their guns. */
	void SyncGuns();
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

	/** Every move of an item goes through here: within a pack, slots, the ground, coolers and unconscious bodies. */
	UFUNCTION(Server, Reliable) void ServerTransfer(FItemPlace From, FItemPlace To);
	// The common ones
	void Move(uint8 Index, int8 X, int8 Y, bool bTurned);
	void Drop(uint8 Index);
	void PickUp(AItemPickup* Pickup);
	void TakeFrom(AFlatlineCharacter* Body, uint8 Index);
	/** A loose organ goes into a cooler; a cooler gives up the last organ put in. */
	void Cooler(uint8 Index);

	/** Looks through an unconscious soldier's things until told otherwise (null) or out of reach. */
	UFUNCTION(Server, Reliable) void ServerSearch(AFlatlineCharacter* Body);
	/** Way 1 fills a magazine by hand, -1 empties it, 0 stops. */
	UFUNCTION(Server, Reliable) void ServerFill(uint8 Index, int8 Way);
	/** Development only: a loaded gun in hand. */
	UFUNCTION(Server, Reliable) void ServerGive(FName Gun);
	/** Sets up the turret or camera in this stack on the ground ahead. Takes standing still. */
	UFUNCTION(Server, Reliable) void ServerDeploy(uint8 Index);
	/** The other way round. */
	UFUNCTION(Server, Reliable) void ServerPackUp(class ADevice* Device);
	/** The fullest fitting magazine goes into a turret; the old one comes back. */
	UFUNCTION(Server, Reliable) void ServerLoad(class ADevice* Device);
	/** The nearest one of this side in reach, or null. */
	class ADevice* FindDevice() const;
	/** Seconds until setting up or packing away is done; 0: not doing either. */
	double GetWorkLeft() const;
	/** The last refusal, for a few seconds. */
	const FString& GetNote() const;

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
	void DropStack(const FPackItem& Stack, FVector Offset = FVector::ZeroVector);
	bool CanSearch(const AFlatlineCharacter* Body) const;
	/** Tries to put it there. What is left stays in Stack. */
	void PutInto(FPackItem& Stack, const FItemPlace& To);
	void StepFilling();
	void BeginWork(FName Item, class ADevice* Device);
	void StepWork();
	/** Free, level ground ahead of the feet. */
	bool FindSpot(FVector& OutGround) const;
	UFUNCTION(Client, Reliable) void ClientNote(const FString& Text);
	void StepSearch();
	UFUNCTION(Client, Reliable) void ClientGuns(const TArray<FPackItem>& NewGuns);
	bool CanHandleItems() const;
	bool CanReach(const AItemPickup* Pickup) const;

	UPROPERTY(Replicated) TArray<FPackItem> Items;
	UPROPERTY() TArray<FPackItem> Guns;
	UPROPERTY(Replicated) FSearched Searched;
	FTimerHandle FillTimer;
	FTimerHandle WorkTimer;
	UPROPERTY(Replicated) double WorkDone = 0; // server time
	FName WorkItem;
	TWeakObjectPtr<class ADevice> WorkDevice;
	FVector WorkFrom = FVector::ZeroVector;
	FString Note;
	double NoteUntil = 0;
	FTimerHandle SearchTimer;
	UPROPERTY(Replicated) uint8 Role = 0;
};
