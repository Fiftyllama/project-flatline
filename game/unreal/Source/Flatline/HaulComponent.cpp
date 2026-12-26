#include "HaulComponent.h"

#include "CareComponent.h"
#include "Components/CapsuleComponent.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr double RopeCm = 95;        // drag distance from bearer to the casualty's head
	constexpr double ShoulderCm = 128;   // carried body height above the bearer's feet
}

UHaulComponent::UHaulComponent()
{
	SetIsReplicatedByDefault(true);
}

void UHaulComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UHaulComponent, Load);
	DOREPLIFETIME(UHaulComponent, Mode);
	DOREPLIFETIME(UHaulComponent, Bearer);
}

AFlatlineCharacter* UHaulComponent::GetCharacter() const
{
	return CastChecked<AFlatlineCharacter>(GetOwner());
}

EHaul UHaulComponent::GetHauledMode() const
{
	return Bearer ? Bearer->GetHaul()->GetMode() : EHaul::None;
}

void UHaulComponent::ServerHaul_Implementation(AFlatlineCharacter* Casualty, EHaul NewMode)
{
	AFlatlineCharacter* Me = GetCharacter();
	if (Load)
	{
		Release();
		return;
	}
	const FOwnVitals& Vitals = Me->GetMedical()->GetVitals();
	const bool bAble = Me->GetMedical()->IsConscious() && !Vitals.GetPainTier().bCollapse && !Vitals.bCrawlOnly && !Bearer
		&& Vitals.Arms >= (NewMode == EHaul::Carry ? 2 : 1);
	const bool bMovable = Casualty && Casualty != Me && Casualty->GetVelocity().SizeSquared() < FMath::Square(50.0);
	if (NewMode == EHaul::None || !bAble || !bMovable || Casualty->GetHaul()->Bearer || Casualty->GetHaul()->Load || !Me->GetCare()->CanReach(Casualty))
	{
		return;
	}
	Load = Casualty;
	Mode = NewMode;
	Casualty->GetHaul()->Bearer = Me;
	Casualty->GetHaul()->OnRep_Bearer();
	UE_LOG(LogFlatline, Log, TEXT("HAUL %s takes %s mode=%d"), *Me->GetName(), *Casualty->GetName(), static_cast<int32>(Mode));
}

void UHaulComponent::Release()
{
	if (AFlatlineCharacter* Casualty = Load)
	{
		UE_LOG(LogFlatline, Log, TEXT("HAUL %s lets go"), *GetCharacter()->GetName());
		const bool bCarried = Mode == EHaul::Carry;
		Load = nullptr;
		Mode = EHaul::None;
		if (IsValid(Casualty))
		{
			if (bCarried)
			{
				Casualty->SetActorLocation(FindPutDownSpot(*Casualty), false, nullptr, ETeleportType::TeleportPhysics);
			}
			Casualty->GetHaul()->Bearer = nullptr;
			Casualty->GetHaul()->OnRep_Bearer();
		}
	}
}

FVector UHaulComponent::FindPutDownSpot(const AFlatlineCharacter& Body) const
{
	const AFlatlineCharacter* Me = GetCharacter();
	const UCapsuleComponent* Capsule = Body.GetCapsuleComponent();
	const FVector Here = Me->GetPose().Feet + FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight() + 3);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlinePutDown), false, Me);
	Params.AddIgnoredActor(&Body);
	for (const double Turn : { 0.0, 90.0, -90.0, 180.0 })
	{
		const FVector To = Here + FRotator(0, Me->GetActorRotation().Yaw + Turn, 0).Vector() * 90;
		FHitResult Hit;
		const bool bClear = !GetWorld()->SweepSingleByChannel(Hit, Here, To, FQuat::Identity, ECC_Pawn, Shape, Params);
		const bool bGround = GetWorld()->LineTraceTestByChannel(To, To - FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight() + 60), ECC_Visibility, Params);
		if (bClear && bGround)
		{
			return To;
		}
	}
	return Here; // boxed in: where the bearer stands is at least known to fit one person
}

void UHaulComponent::Struggle()
{
	if (Bearer && GetCharacter()->GetMedical()->IsConscious())
	{
		ServerBreakFree();
	}
}

void UHaulComponent::ServerBreakFree_Implementation()
{
	BreakFree();
}

void UHaulComponent::BreakFree()
{
	if (Bearer && GetCharacter()->GetMedical()->IsConscious())
	{
		Bearer->GetHaul()->Release();
	}
}

void UHaulComponent::CheckHaul()
{
	if (Bearer && (!IsValid(Bearer) || Bearer->GetHaul()->Load != GetOwner()))
	{
		Bearer = nullptr;
		OnRep_Bearer();
	}
	if (!Load)
	{
		return;
	}
	const AFlatlineCharacter* Me = GetCharacter();
	const FOwnVitals& Vitals = Me->GetMedical()->GetVitals();
	const bool bAble = Me->GetMedical()->IsConscious() && !Vitals.GetPainTier().bCollapse && !Vitals.bCrawlOnly && Vitals.Arms >= (Mode == EHaul::Carry ? 2 : 1);
	const bool bTooFar = IsValid(Load) && FVector::Dist(Load->GetActorLocation(), Me->GetActorLocation()) > 320; // caught on something
	if (!IsValid(Load) || !bAble || bTooFar)
	{
		Release();
	}
}

void UHaulComponent::OnRep_Bearer()
{
	SetHeld(Bearer != nullptr);
}

void UHaulComponent::SetHeld(bool bHeld)
{
	if (bHeld == bHeldLocally)
	{
		return;
	}
	bHeldLocally = bHeld;
	UFlatlineMovement* Movement = GetCharacter()->GetFlatlineMovement();
	// A held body has no movement of its own. Its owner keeps sending (empty) moves so both clocks stay in step;
	// the server must not judge their position, because the bearer decides it.
	Movement->StopMovementImmediately();
	Movement->bIgnoreClientMovementErrorChecksAndCorrection = bHeld;
	if (GetCharacter()->GetLocalRole() == ROLE_SimulatedProxy)
	{
		Movement->SetComponentTickEnabled(!bHeld);
	}
	if (bHeld)
	{
		Movement->DisableMovement();
	}
	else
	{
		Movement->SetMovementMode(MOVE_Falling);
	}
}

void UHaulComponent::FollowBearer()
{
	if (!Bearer)
	{
		return;
	}
	AFlatlineCharacter* Me = GetCharacter();
	const FVector BearerFeet = Bearer->GetPose().Feet;
	const float HalfHeight = Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (GetHauledMode() == EHaul::Carry)
	{
		// Lying across the shoulders; the body's length runs left to right.
		const FRotator Across(0, Bearer->GetActorRotation().Yaw + 90, 0);
		Me->SetActorLocationAndRotation(BearerFeet + FVector(0, 0, ShoulderCm + HalfHeight) + Across.RotateVector(FVector(Me->GetPose().Lie > 0 ? 90 : -90, 0, 0)) - Bearer->GetActorForwardVector() * 22, Across, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	// Like a short rope: the casualty only moves when it goes taut, and trails behind.
	const FVector Here = Me->GetActorLocation();
	FVector Offset = Here - (BearerFeet + FVector(0, 0, HalfHeight + 3));
	const double Height = Offset.Z;
	Offset.Z = 0;
	FVector Target = Here;
	if (Offset.Size() > RopeCm)
	{
		Target -= Offset.GetSafeNormal() * (Offset.Size() - RopeCm);
	}
	Target.Z -= FMath::Clamp(Height, -30.0, 30.0) * 0.5; // follow slopes and steps
	const FRotator Facing(0, (-Offset).Rotation().Yaw + (Me->GetPose().Lie > 0 ? 0 : 180), 0); // head towards the bearer
	Me->SetActorLocationAndRotation(Target, Facing, true);
}
