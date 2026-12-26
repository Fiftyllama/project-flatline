#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HaulComponent.generated.h"

class AFlatlineCharacter;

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
	/** How this body is being hauled, if it is. */
	EHaul GetHauledMode() const;

	/** Starts, or lets go if already hauling. */
	UFUNCTION(Server, Reliable) void ServerHaul(AFlatlineCharacter* Casualty, EHaul NewMode);
	/** Server only. */
	void Release();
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
	/** A clear spot beside this soldier for a body with the given capsule. */
	FVector FindPutDownSpot(const AFlatlineCharacter& Body) const;
	void SetHeld(bool bHeld);
	UFUNCTION() void OnRep_Bearer();
	AFlatlineCharacter* GetCharacter() const;

	UPROPERTY(Replicated) TObjectPtr<AFlatlineCharacter> Load;
	UPROPERTY(Replicated) EHaul Mode = EHaul::None;
	UPROPERTY(ReplicatedUsing = OnRep_Bearer) TObjectPtr<AFlatlineCharacter> Bearer;
	bool bHeldLocally = false;
};
