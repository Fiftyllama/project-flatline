#include "HaulComponent.h"

#include "CareComponent.h"
#include "Components/CapsuleComponent.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "MedicalComponent.h"
#include "EngineUtils.h"
#include "MedicalTables.h"
#include "Net/UnrealNetwork.h"
#include "Theatre.h"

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
	DOREPLIFETIME(UHaulComponent, Table);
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
		AOperatingTable* Free = FindFreeTable();
		Release(Free);
		return;
	}
	const FOwnVitals& Vitals = Me->GetMedical()->GetVitals();
	const bool bAble = Me->GetMedical()->IsConscious() && !Vitals.GetPainTier().bCollapse && !Vitals.bCrawlOnly && !IsHeld()
		&& Vitals.Arms >= (NewMode == EHaul::Carry ? 2 : 1);
	const bool bMovable = Casualty && Casualty != Me && Casualty->GetVelocity().SizeSquared() < FMath::Square(50.0);
	if (NewMode == EHaul::None || !bAble || !bMovable || Casualty->GetHaul()->Bearer || Casualty->GetHaul()->Load || !Me->GetCare()->CanReach(Casualty))
	{
		UE_LOG(LogFlatline, Log, TEXT("HAUL %s refused able=%d speed=%.0f reach=%d"), *Me->GetName(), bAble, Casualty ? Casualty->GetVelocity().Size() : -1.0, Casualty && Me->GetCare()->CanReach(Casualty));
		return;
	}
	Casualty->GetHaul()->Table = nullptr;
	Load = Casualty;
	Mode = NewMode;
	Casualty->GetHaul()->Bearer = Me;
	Casualty->GetHaul()->OnRep_Bearer();
	UE_LOG(LogFlatline, Log, TEXT("HAUL %s takes %s mode=%d"), *Me->GetName(), *Casualty->GetName(), static_cast<int32>(Mode));
}

void UHaulComponent::Release(AOperatingTable* Onto)
{
	if (AFlatlineCharacter* Casualty = Load)
	{
		UE_LOG(LogFlatline, Log, TEXT("HAUL %s lets go"), *GetCharacter()->GetName());
		const bool bCarried = Mode == EHaul::Carry;
		Load = nullptr;
		Mode = EHaul::None;
		if (IsValid(Casualty))
		{
			if (bCarried && !Onto)
			{
				Casualty->SetActorLocation(FindPutDownSpot(*Casualty), false, nullptr, ETeleportType::TeleportPhysics);
			}
			Casualty->GetCharacterMovement()->StopMovementImmediately(); // no leftover speed from being pulled along
			Casualty->GetHaul()->Bearer = nullptr;
			Casualty->GetHaul()->LieOn(Onto);
			if (!Onto)
			{
				Casualty->GetHaul()->ClientPutDown(Casualty->GetActorLocation());
			}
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

AOperatingTable* UHaulComponent::FindFreeTable() const
{
	for (TActorIterator<AOperatingTable> It(GetWorld()); It; ++It)
	{
		if (!It->GetOccupant() && FVector::Dist2D(It->GetActorLocation(), GetCharacter()->GetPose().Feet) < Flatline::Content::GetMedicalTables()->CareReachCm)
		{
			return *It;
		}
	}
	return nullptr;
}

void UHaulComponent::ServerLieDown_Implementation()
{
	AOperatingTable* Free = FindFreeTable();
	if (Free && !IsHeld() && !Load && GetCharacter()->GetMedical()->IsConscious())
	{
		LieOn(Free);
	}
}

void UHaulComponent::LieOn(AOperatingTable* NewTable)
{
	Table = NewTable;
	OnRep_Bearer();
}

void UHaulComponent::LeaveTable()
{
	if (!Table)
	{
		return;
	}
	AFlatlineCharacter* Me = GetCharacter();
	const UCapsuleComponent* Capsule = Me->GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineLeaveTable), false, Me);
	// Up on the side they are looking towards.
	const double Near = FVector::DotProduct(Table->GetActorRightVector(), Me->GetLookRotation().Vector()) >= 0 ? 100 : -100;
	for (const FVector& Side : { FVector(0, Near, 0), FVector(0, -Near, 0), FVector(160, 0, 0), FVector(-160, 0, 0), FVector(0, 0, 85) }) // last: on top of it
	{
		const FVector To = Table->GetActorLocation() + Table->GetActorRotation().RotateVector(Side) + FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight() + 3);
		if (Side.Z > 0 || !GetWorld()->OverlapBlockingTestByChannel(To, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			Me->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
	}
	Table = nullptr;
	OnRep_Bearer();
	ClientPutDown(Me->GetActorLocation());
}

void UHaulComponent::ClientPutDown_Implementation(FVector Location)
{
	if (GetOwner()->HasAuthority())
	{
		return;
	}
	Bearer = nullptr;
	Table = nullptr;
	SetHeld(false);
	GetOwner()->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	// Moves made while held must not be replayed on top of this.
	FNetworkPredictionData_Client_Character* Moves = GetCharacter()->GetCharacterMovement()->GetPredictionData_Client_Character();
	Moves->SavedMoves.Reset();
	Moves->PendingMove = nullptr;
	GetCharacter()->GetCharacterMovement()->StopMovementImmediately();
}

void UHaulComponent::Struggle()
{
	if (IsHeld() && GetCharacter()->GetMedical()->IsConscious())
	{
		ServerBreakFree();
	}
}

void UHaulComponent::ServerBreakFree_Implementation()
{
	UE_LOG(LogFlatline, Verbose, TEXT("BREAKFREE %s held=%d"), *GetCharacter()->GetName(), IsHeld());
	BreakFree();
}

void UHaulComponent::BreakFree()
{
	if (IsHeld() && GetCharacter()->GetMedical()->IsConscious())
	{
		Bearer ? Bearer->GetHaul()->Release() : LeaveTable();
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
	SetHeld(IsHeld());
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
	// Someone else's held body needs no movement of its own. Checked every frame, because a brain transplant can make the body
	// yours, or stop it being yours, while it is held.
	UFlatlineMovement* Movement = GetCharacter()->GetFlatlineMovement();
	const bool bMoves = !(bHeldLocally && GetCharacter()->GetLocalRole() == ROLE_SimulatedProxy);
	if (Movement->IsComponentTickEnabled() != bMoves)
	{
		Movement->SetComponentTickEnabled(bMoves);
	}
	if (Table && !Bearer)
	{
		AFlatlineCharacter* Patient = GetCharacter();
		Patient->SetActorLocationAndRotation(Table->GetHeadSpot() + FVector(0, 0, Patient->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0, Table->GetActorRotation().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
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
