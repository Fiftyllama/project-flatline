#include "FlatlineMovement.h"

#include "Components/CapsuleComponent.h"
#include "FlatlineCharacter.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "MedicalTables.h"

namespace
{
	// Values carried over from the Salt Cut build, in cm.
	constexpr float Speeds[] = { 440, 245, 125 };
	constexpr float SprintSpeed = 710;
	constexpr float OxygenSpeed[] = { 1.f, 0.72f, 0.4f, 0.f };

	class FSavedMove_Flatline : public FSavedMove_Character
	{
	public:
		using Super = FSavedMove_Character;
		EStance WantedStance = EStance::Stand;
		bool bWantsSprint = false;

		virtual void Clear() override
		{
			Super::Clear();
			WantedStance = EStance::Stand;
			bWantsSprint = false;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			return Super::GetCompressedFlags() | (static_cast<uint8>(WantedStance) * FLAG_Custom_0) | (bWantsSprint ? FLAG_Custom_2 : 0);
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const override
		{
			const FSavedMove_Flatline* Other = static_cast<const FSavedMove_Flatline*>(NewMove.Get());
			return WantedStance == Other->WantedStance && bWantsSprint == Other->bWantsSprint && Super::CanCombineWith(NewMove, Character, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* Character, float InDeltaTime, const FVector& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(Character, InDeltaTime, NewAccel, ClientData);
			const UFlatlineMovement* Movement = CastChecked<UFlatlineMovement>(Character->GetCharacterMovement());
			WantedStance = Movement->WantedStance;
			bWantsSprint = Movement->bWantsSprint;
		}
	};

	class FPredictionData_Flatline : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FPredictionData_Flatline(const UCharacterMovementComponent& Movement) : FNetworkPredictionData_Client_Character(Movement) {}
		virtual FSavedMovePtr AllocateNewMove() override { return FSavedMovePtr(new FSavedMove_Flatline()); }
	};
}

UFlatlineMovement::UFlatlineMovement()
{
	MaxAcceleration = 2300;
	BrakingDecelerationWalking = 3200;
	bUseSeparateBrakingFriction = true;
	BrakingFriction = 0;
	JumpZVelocity = 450;
	GravityScale = 1200.f / 980.f;
	AirControl = 1;
	MaxStepHeight = 35;
	bNetworkAlwaysReplicateTransformUpdateTimestamp = true; // lag compensation needs to know when a position was true
	bRunPhysicsWithNoController = true; // training casualties have no controller
	NavAgentProps.bCanCrouch = false;   // stance is handled here, not by the engine's crouch
}

const AFlatlineCharacter* UFlatlineMovement::GetCharacter() const
{
	return CastChecked<AFlatlineCharacter>(CharacterOwner);
}

bool UFlatlineMovement::IsSprinting() const
{
	if (!CharacterOwner || !bWantsSprint || Stance != EStance::Stand || !IsMovingOnGround())
	{
		return false;
	}
	const FOwnVitals& Vitals = GetCharacter()->GetMedical()->GetVitals();
	return !Vitals.bExhausted && Vitals.OxygenBand == 0 && !GetCharacter()->GetHaul()->IsHauling()
		&& FVector::DotProduct(Acceleration.GetSafeNormal(), CharacterOwner->GetActorForwardVector()) > 0.3;
}

float UFlatlineMovement::GetMaxSpeed() const
{
	if (!CharacterOwner)
	{
		return Super::GetMaxSpeed();
	}
	const FOwnVitals& Vitals = GetCharacter()->GetMedical()->GetVitals();
	// Worst penalty wins; they do not multiply (medical-system-v1.md 7).
	const Flatline::Content::FMedicalTables& Tables = *Flatline::Content::GetMedicalTables();
	const EHaul Haul = GetCharacter()->GetHaul()->GetMode();
	const float HaulSpeed = Haul == EHaul::Drag ? Tables.DragSpeed : Haul == EHaul::Carry ? Tables.CarrySpeed : 1.0;
	const float Legs = Stance == EStance::Prone ? 1.f : 1.f - static_cast<float>(Tables.Config.LegSlowdown) * Vitals.LegLoad / 100.f;
	const float Injury = FMath::Min3(OxygenSpeed[Vitals.OxygenBand], Legs, static_cast<float>(Vitals.GetPainTier().Speed));
	const float Scale = Injury * HaulSpeed; // a load is not an injury, so it adds
	return (IsSprinting() ? SprintSpeed : Speeds[static_cast<int32>(Stance)]) * Scale;
}

bool UFlatlineMovement::CanAttemptJump() const
{
	return Stance == EStance::Stand && !GetCharacter()->GetHaul()->IsHauling() && GetCharacter()->GetMedical()->GetVitals().OxygenBand < 2 && Super::CanAttemptJump();
}

void UFlatlineMovement::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	if (CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}
	const FOwnVitals& Vitals = GetCharacter()->GetMedical()->GetVitals();
	const EStance Injury = Vitals.OxygenBand >= 3 || Vitals.bCrawlOnly ? EStance::Prone : Vitals.OxygenBand == 2 ? EStance::Crouch : EStance::Stand;
	const EStance Lowest = FMath::Max(Injury, static_cast<EStance>(Vitals.GetPainTier().MinStance));
	EStance Target = FMath::Max(WantedStance, Lowest);
	if (GetCharacter()->GetHaul()->GetMode() == EHaul::Carry && Target == EStance::Prone && Lowest != EStance::Prone)
	{
		Target = EStance::Crouch; // no crawling with someone on your back
	}
	bBlocked = false;
	if (Target != Stance)
	{
		ChangeStance(Target);
	}
}

bool UFlatlineMovement::Fits(EStance NewStance) const
{
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const float Rise = StanceHalfHeights[static_cast<int32>(NewStance)] - Capsule->GetUnscaledCapsuleHalfHeight();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetUnscaledCapsuleRadius() - 1, StanceHalfHeights[static_cast<int32>(NewStance)] - 1);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineStance), false, CharacterOwner);
	FCollisionResponseParams Response;
	InitCollisionParams(Params, Response);
	return !GetWorld()->OverlapBlockingTestByChannel(UpdatedComponent->GetComponentLocation() + FVector(0, 0, Rise), FQuat::Identity,
		UpdatedComponent->GetCollisionObjectType(), Shape, Params, Response);
}

void UFlatlineMovement::ChangeStance(EStance NewStance)
{
	if (NewStance < Stance)
	{
		// Rising: take the highest stance that fits under whatever is overhead.
		while (NewStance < Stance && !Fits(NewStance))
		{
			bBlocked = true;
			NewStance = static_cast<EStance>(static_cast<uint8>(NewStance) + 1);
		}
		if (NewStance == Stance)
		{
			return;
		}
	}
	UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const float Change = StanceHalfHeights[static_cast<int32>(NewStance)] - Capsule->GetUnscaledCapsuleHalfHeight();
	// Keep the feet where they are. Grow only after moving up, shrink before moving down.
	if (Change > 0)
	{
		UpdatedComponent->MoveComponent(FVector(0, 0, Change), UpdatedComponent->GetComponentQuat(), false, nullptr, MOVECOMP_NoFlags, ETeleportType::TeleportPhysics);
	}
	Capsule->SetCapsuleSize(Capsule->GetUnscaledCapsuleRadius(), StanceHalfHeights[static_cast<int32>(NewStance)]);
	if (Change < 0)
	{
		UpdatedComponent->MoveComponent(FVector(0, 0, Change), UpdatedComponent->GetComponentQuat(), true, nullptr, MOVECOMP_NoFlags, ETeleportType::TeleportPhysics);
	}
	Stance = NewStance;
	bForceNextFloorCheck = true;
}

void UFlatlineMovement::ApplyRemoteStance(EStance NewStance)
{
	// The replicated location already belongs to the new capsule size.
	Stance = NewStance;
	UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	Capsule->SetCapsuleSize(Capsule->GetUnscaledCapsuleRadius(), StanceHalfHeights[static_cast<int32>(NewStance)]);
	bShrinkProxyCapsule = true;
	AdjustProxyCapsuleSize();
}

void UFlatlineMovement::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	WantedStance = static_cast<EStance>(FMath::Min((Flags / FSavedMove_Character::FLAG_Custom_0) & 3, 2));
	bWantsSprint = (Flags & FSavedMove_Character::FLAG_Custom_2) != 0;
}

void UFlatlineMovement::ReceiveTestMove(float Stamp, const FVector& Accel, const FRotator& Look, uint8 Flags)
{
#if !UE_BUILD_SHIPPING
	bIgnoreClientMovementErrorChecksAndCorrection = true; // there is no client whose position could differ
	FCharacterNetworkMoveData Move;
	Move.TimeStamp = Stamp;
	Move.Acceleration = Accel;
	Move.ControlRotation = Look;
	Move.CompressedMoveFlags = Flags;
	Move.Location = UpdatedComponent->GetComponentLocation();
	Move.MovementMode = PackNetworkMovementMode();
	ServerMove_PerformMovement(Move);
#endif
}

bool UFlatlineMovement::ClientUpdatePositionAfterServerUpdate()
{
	// Replaying old moves overwrites the player's current intent; put it back.
	const EStance RealStance = WantedStance;
	const bool bRealSprint = bWantsSprint;
	const bool bResult = Super::ClientUpdatePositionAfterServerUpdate();
	WantedStance = RealStance;
	bWantsSprint = bRealSprint;
	return bResult;
}

FNetworkPredictionData_Client* UFlatlineMovement::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		const_cast<UFlatlineMovement*>(this)->ClientPredictionData = new FPredictionData_Flatline(*this);
	}
	return ClientPredictionData;
}
