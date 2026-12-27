#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HaulComponent.generated.h"

class AFlatlineCharacter;
class AOperatingTable;

UENUM()
enum class EHaul : uint8 { None, Drag, Carry };

/**
 * Moving people, conscious or not. A conscious one gets free by doing anything but looking around. Drag: slow, body trails behind, a one-handed weapon still works. Carry: faster, hands full.
 * The server owns who hauls whom; the hauled body follows its bearer on every machine.
 */
UCLASS()
class FLATLINE_API UHaulComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHaulComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsHauling() const { return Load != nullptr; }
	EHaul GetMode() const { return Load ? Mode : EHaul::None; }
	AFlatlineCharacter* GetLoad() const { return Load; }
	AFlatlineCharacter* GetBearer() const { return Bearer; }
	/** The operating table this soldier lies on, if any. */
	AOperatingTable* GetTable() const { return Table; }
	/** Position decided by a bearer or a table instead of by this soldier. */
	bool IsHeld() const { return Bearer || Table; }
	/** A free table within reach, or null. */
	AOperatingTable* FindFreeTable() const;
	/** How this body is being hauled, if it is. */
	EHaul GetHauledMode() const;

	/** Starts, or lets go if already hauling: onto a free operating table if one is in reach. */
	UFUNCTION(Server, Reliable) void ServerHaul(AFlatlineCharacter* Casualty, EHaul NewMode);
	/** Lie down on a free table in reach. */
	UFUNCTION(Server, Reliable) void ServerLieDown();
	/** Server only. */
	void LieOn(AOperatingTable* NewTable);
	void LeaveTable();
	/** Server only. Puts the body down, or straight onto a table. */
	void Release(AOperatingTable* Onto = nullptr);
	/** Server moved this body itself: its owner must take the new place as given. */
	UFUNCTION(Client, Reliable) void ClientPutDown(FVector Location);
	/** Owning client: this player did something while being moved. */
	void Struggle();
	/** Server only: ends being moved, if conscious. */
	void BreakFree();

	/** Called from the hauled body's tick on every machine. */
	void FollowBearer();
	/** Server only: lets go when either side can no longer do this. */
	void CheckHaul();

private:
	UFUNCTION(Server, Reliable) void ServerBreakFree();
	/** The owner's own machine ends the hold at exactly the server's position; movement corrections alone can be lost. */
	/** A clear spot beside this soldier for a body with the given capsule. */
	FVector FindPutDownSpot(const AFlatlineCharacter& Body) const;
	void SetHeld(bool bHeld);
	UFUNCTION() void OnRep_Bearer();
	AFlatlineCharacter* GetCharacter() const;

	UPROPERTY(Replicated) TObjectPtr<AFlatlineCharacter> Load;
	UPROPERTY(Replicated) EHaul Mode = EHaul::None;
	UPROPERTY(ReplicatedUsing = OnRep_Bearer) TObjectPtr<AFlatlineCharacter> Bearer;
	UPROPERTY(ReplicatedUsing = OnRep_Bearer) TObjectPtr<AOperatingTable> Table;
	bool bHeldLocally = false;
};
