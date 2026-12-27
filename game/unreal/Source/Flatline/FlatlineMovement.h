#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "FlatlineMovement.generated.h"

class AFlatlineCharacter;

UENUM()
enum class EStance : uint8 { Stand, Crouch, Prone };

/** Capsule half height per stance, cm. */
inline constexpr float StanceHalfHeights[] = { 90, 61, 40 };

/**
 * RO2-style infantry movement, predicted on the owning client. Stance and sprint travel inside the saved moves,
 * so the server replays exactly what the client did. Injuries limit both sides through FOwnVitals.
 */
UCLASS()
class FLATLINE_API UFlatlineMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UFlatlineMovement();

	// Intent, set by input and restored from saved moves
	EStance WantedStance = EStance::Stand;
	bool bWantsSprint = false;

	EStance GetStance() const { return Stance; }
	bool IsSprinting() const;
	bool IsStandBlocked() const { return bBlocked; }
	/** Applies a stance replicated to another player's copy. */
	void ApplyRemoteStance(EStance NewStance);

	/** Load test only: a move as if it had come from this player's client. */
	void ReceiveTestMove(float Stamp, const FVector& Accel, const FRotator& Look, uint8 Flags);

	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

private:
	void ChangeStance(EStance NewStance);
	bool Fits(EStance NewStance) const;
	const AFlatlineCharacter* GetCharacter() const;

	EStance Stance = EStance::Stand;
	bool bBlocked = false;
};
