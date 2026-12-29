#include "Device.h"

#include "Brain.h"
#include "CareComponent.h"
#include "Camera/CameraTypes.h"
#include "Art.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "GameFramework/PlayerController.h"
#include "HaulComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"
#include "Round.h"
#include "Shots.h"
#include "WeaponComponent.h"

using namespace Flatline;

ADevice::ADevice()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true; // its operator may be anywhere
	SetNetUpdateFrequency(20);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	auto Part = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* New = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		New->SetupAttachment(GetRootComponent());
		New->SetCollisionProfileName(TEXT("BlockAll"));
		New->SetCanEverAffectNavigation(false);
		return New;
	};
	Post = Part(TEXT("Post"));
	Head = Part(TEXT("Head"));
	Barrel = Part(TEXT("Barrel"));
	Barrel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADevice::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADevice, Item, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADevice, Side, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADevice, bFixed, COND_InitialOnly);
	DOREPLIFETIME(ADevice, Rounds);
	DOREPLIFETIME(ADevice, bMag);
	DOREPLIFETIME(ADevice, Health);
	DOREPLIFETIME(ADevice, Aim);
	DOREPLIFETIME(ADevice, bManned);
}

ADevice* ADevice::Place(UWorld& World, const FPackItem& Stack, uint8 Side, const FVector& Ground, double Yaw, bool bFixed)
{
	const FTransform At(FRotator(0, Yaw, 0), Ground);
	ADevice* Device = World.SpawnActorDeferred<ADevice>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Device->Item = Stack.Item;
	Device->Side = Side;
	Device->bFixed = bFixed;
	Device->Rounds = Stack.Rounds;
	Device->bMag = Stack.bMag;
	Device->Health = Device->GetSpec().Health * (100 - Stack.Wear) / 100;
	Device->FinishSpawning(At);
	UE_LOG(LogFlatline, Log, TEXT("DEVICE %s set up for side %d fixed=%d"), *Stack.Item.ToString(), Side, bFixed);
	return Device;
}

FPackItem ADevice::ToItem() const
{
	FPackItem Stack;
	Stack.Item = Item;
	Stack.Count = 1;
	Stack.Rounds = Rounds;
	Stack.bMag = bMag;
	Stack.Wear = 100 - GetHealthPercent();
	return Stack;
}

const Content::FDeviceSpec& ADevice::GetSpec() const
{
	static const Content::FDeviceSpec None;
	const Content::FDeviceSpec* Spec = Content::GetMedicalTables()->Devices.Find(Item);
	return Spec ? *Spec : None;
}

const Content::FWeaponSpec* ADevice::GetGun() const
{
	const int32 Weapon = GetSpec().Weapon;
	return Weapon >= 0 ? &Content::GetMedicalTables()->Weapons[Weapon] : nullptr;
}

FVector ADevice::GetEye() const
{
	return GetActorLocation() + FVector(0, 0, bFixed ? GetSpec().BaseHeightCm : GetSpec().HeightCm);
}

FVector2f ADevice::Clamp(FVector2f Turn) const
{
	const Content::FDeviceSpec& Spec = GetSpec();
	return FVector2f(FMath::Clamp<float>(FRotator3f::NormalizeAxis(Turn.X), -Spec.YawLimit, Spec.YawLimit), FMath::Clamp<float>(FRotator3f::NormalizeAxis(Turn.Y), Spec.PitchMin, Spec.PitchMax));
}

FVector2f ADevice::TurnTo(const FVector& Direction) const
{
	const FRotator Wanted = Direction.Rotation();
	return Clamp(FVector2f(Wanted.Yaw - GetActorRotation().Yaw, Wanted.Pitch));
}

FVector ADevice::DirectionOf(FVector2f Turn) const
{
	return FRotator(Turn.Y, GetActorRotation().Yaw + Turn.X, 0).Vector();
}

int32 ADevice::GetHealthPercent() const
{
	return FMath::Clamp(FMath::CeilToInt(100 * Health / FMath::Max(GetSpec().Health, 1.0)), 0, 100);
}

void ADevice::BeginPlay()
{
	Super::BeginPlay();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Build = [&](UStaticMeshComponent* Part, const FVector& Size, const FLinearColor& Color)
	{
		Part->SetStaticMesh(Cube);
		Part->SetRelativeScale3D(Size / 100);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Part->SetMaterial(0, Material);
	};
	const bool bGun = GetGun() != nullptr;
	const double Height = GetEye().Z - GetActorLocation().Z;
	const double Low = Height - (bGun ? 16 : 8);
	const double Width = bGun ? 30 : 8;
	Build(Post, FVector(Width, Width, Low), FLinearColor(0.05f, 0.055f, 0.06f));
	Post->SetRelativeLocation(FVector(0, 0, Low / 2));
	Build(Head, bGun ? FVector(46, 40, 32) : FVector(22, 14, 14), Side ? SideColor(Side) : FLinearColor(0.12f, 0.13f, 0.12f));
	Build(Barrel, bGun ? FVector(60, 7, 7) : FVector(8, 9, 9), FLinearColor(0.02f, 0.02f, 0.022f));
	if (GetNetMode() != NM_DedicatedServer)
	{
		// The boxes stay as what bullets hit; the models hang on them and undo their stretch.
		const FLinearColor Tint = Art::Uniform(Side);
		Art::Add(*this, GetRootComponent(), TEXT("turret_post"), FTransform(FQuat::Identity, FVector::ZeroVector, FVector(bGun ? 1 : 0.55, bGun ? 1 : 0.55, Low / 100)));
		UStaticMeshComponent* Top = Art::Add(*this, Head, bGun ? TEXT("turret_head") : TEXT("camera_head"), FTransform::Identity, Tint);
		Top->SetUsingAbsoluteScale(true);
		Top->SetWorldScale3D(FVector::OneVector);
		for (UStaticMeshComponent* Box : { Post.Get(), Head.Get(), Barrel.Get() })
		{
			Box->SetHiddenInGame(true, false);
		}
	}
}

void ADevice::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && bManned && !Operator.IsValid())
	{
		bManned = false; // its player left the game
	}
	const UOperatorComponent* Mine = GetNetMode() == NM_DedicatedServer ? nullptr : UOperatorComponent::Local(*GetWorld());
	const FVector2f Shown = Mine && Mine->GetUsing() == this ? Mine->GetTurn() : Aim;
	const FQuat Facing = FRotator(Shown.Y, Shown.X, 0).Quaternion();
	const FVector Sight = GetEye() - GetActorLocation();
	Head->SetRelativeLocationAndRotation(Sight, Facing);
	Barrel->SetRelativeLocationAndRotation(Sight + Facing.GetForwardVector() * (GetGun() ? 50 : 14), Facing);
}

void ADevice::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	const UOperatorComponent* Mine = GetNetMode() == NM_DedicatedServer ? nullptr : UOperatorComponent::Local(*GetWorld());
	const FVector Way = DirectionOf(Mine && Mine->GetUsing() == this ? Mine->GetTurn() : Aim);
	OutResult.Location = GetEye() + (GetGun() ? Way * 26 + FVector(0, 0, 14) : Way * 22); // over the barrel, or out of the lens
	OutResult.Rotation = Way.Rotation();
	OutResult.FOV = 80;
}

void ADevice::TakeShot(double Damage)
{
	Health -= Damage;
	if (Health <= 0 && !IsActorBeingDestroyed())
	{
		UE_LOG(LogFlatline, Log, TEXT("DEVICE %s destroyed"), *Item.ToString());
		Destroy(); // its operator notices on their next tick
	}
}

bool ADevice::Fire(const FVector& Direction, double SeenTime, TFunction<void()> OnHit)
{
	const Content::FWeaponSpec* Gun = GetGun();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Gun || Rounds == 0 || Now + 0.06 < ReadyAt) // the same allowance for network jitter as a hand-held gun
	{
		return false;
	}
	--Rounds;
	ReadyAt = FMath::Max(ReadyAt, Now - 0.06) + Gun->IntervalSec;
	Shots::Fire(*this, GetSpec().Weapon, GetEye(), Direction, SeenTime, MoveTemp(OnHit));
	MulticastShot(Direction);
	return true;
}

void ADevice::MulticastShot_Implementation(FVector_NetQuantizeNormal Direction)
{
	const UOperatorComponent* Mine = UOperatorComponent::Local(*GetWorld());
	if (GetSpec().Weapon >= 0 && !(Mine && Mine->GetUsing() == this)) // its operator saw it leave at once
	{
		ShowShot(Direction, false);
	}
}

void ADevice::ShowShot(const FVector& Direction, bool bOwn)
{
	const FVector Muzzle = Head->GetComponentLocation() + Direction * 82;
	Shots::Hear(*GetWorld(), GetSpec().Weapon, GetEye(), Direction, Muzzle);
	Shots::Show(*this, GetSpec().Weapon, GetEye(), Direction, Muzzle, bOwn);
}

// ---- Operator ----

UOperatorComponent::UOperatorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UOperatorComponent* UOperatorComponent::Of(const APlayerState* Player)
{
	const AFlatlinePlayerState* Mine = Cast<AFlatlinePlayerState>(Player);
	return Mine ? Mine->Operator.Get() : nullptr;
}

UOperatorComponent* UOperatorComponent::Local(const UWorld& World)
{
	const APlayerController* Player = World.GetFirstPlayerController();
	return Player && Player->IsLocalController() ? Of(Player->PlayerState) : nullptr;
}

APlayerController* UOperatorComponent::GetPlayer() const
{
	return CastChecked<APlayerState>(GetOwner())->GetPlayerController();
}

void UOperatorComponent::NoteActive() const
{
	CastChecked<AFlatlinePlayerState>(GetOwner())->LastActive = GetWorld()->GetTimeSeconds();
}

FString UOperatorComponent::WhyNot(const ADevice& Device) const
{
	const APlayerController* Player = GetPlayer();
	if (!Player || Device.Side != AFlatlinePlayerState::SideOf(Player->PlayerState)) return TEXT("Not your side's");
	if (Device.bManned && Using != &Device) return TEXT("Someone else is using it");
	if (const ABrainView* Brain = Cast<ABrainView>(Player->GetPawn()))
	{
		return Brain->GetPlace() == EBrainPlace::Storage ? FString() : TEXT("Only a brain in storage can control it");
	}
	const AFlatlineCharacter* Body = Cast<AFlatlineCharacter>(Player->GetPawn());
	if (!Body) return TEXT("No body or brain");
	if (Body->GetMedical()->IsConscious())
	{
		if (FVector::Dist2D(Body->GetPose().Feet, Device.GetActorLocation()) > Content::GetMedicalTables()->CareReachCm) return TEXT("Too far away");
		if (Body->GetHaul()->IsHeld() || !Body->GetWeapon()->HandsFree()) return TEXT("Your hands are not free");
	}
	return FString();
}

bool UOperatorComponent::IsAwake() const
{
	const APlayerController* Player = GetPlayer();
	const AFlatlineCharacter* Body = Player ? Cast<AFlatlineCharacter>(Player->GetPawn()) : nullptr;
	return Body && Body->GetMedical()->IsConscious();
}

void UOperatorComponent::Take(ADevice* Device)
{
	bTookAwake = IsAwake();
	if (Using && Using->Operator == this)
	{
		Using->Operator = nullptr;
		Using->bManned = false;
	}
	Using = Device;
	APlayerController* Player = GetPlayer();
	if (Using)
	{
		if (Using->GetGun())
		{
			Using->Operator = this;
			Using->bManned = true;
		}
		UE_LOG(LogFlatline, Log, TEXT("DEVICE %s controlled by %s"), *Using->Item.ToString(), *GetOwner()->GetName());
	}
	if (Player)
	{
		Player->SetViewTarget(Using ? static_cast<AActor*>(Using) : Player->GetPawn());
	}
	ClientUsing(Using);
}

void UOperatorComponent::Release()
{
	Take(nullptr);
}

void UOperatorComponent::ServerUse_Implementation(ADevice* Device)
{
	NoteActive();
	if (!Device)
	{
		if (Using) Release();
	}
	else if (WhyNot(*Device).IsEmpty())
	{
		Take(Device);
	}
}

void UOperatorComponent::ServerNext_Implementation()
{
	NoteActive();
	TArray<ADevice*> All;
	for (TActorIterator<ADevice> It(GetWorld()); It; ++It)
	{
		if (WhyNot(**It).IsEmpty()) All.Add(*It);
	}
	const int32 Next = All.IndexOfByKey(Using.Get()) + 1;
	if (All.IsValidIndex(Next))
	{
		Take(All[Next]);
	}
	else if (Using)
	{
		Release();
	}
}

void UOperatorComponent::ServerAim_Implementation(FVector2f NewTurn)
{
	if (Using && Using->GetGun() && !NewTurn.ContainsNaN())
	{
		NoteActive();
		Using->Aim = Using->Clamp(NewTurn);
	}
}

void UOperatorComponent::ServerFire_Implementation(FVector2f NewTurn, double SeenTime)
{
	if (!IsValid(Using) || NewTurn.ContainsNaN() || !WhyNot(*Using).IsEmpty())
	{
		return;
	}
	NoteActive();
	Using->Aim = Using->Clamp(NewTurn);
	Using->Fire(Using->DirectionOf(Using->Aim), SeenTime, [Mine = TWeakObjectPtr<UOperatorComponent>(this)]
	{
		if (Mine.IsValid())
		{
			Mine->ClientConfirmHit();
		}
	});
}

void UOperatorComponent::ClientConfirmHit_Implementation()
{
	Confirm = 1;
	Sounds::Play(GetWorld(), Sounds::ECue::Confirm);
}

void UOperatorComponent::ClientUsing_Implementation(ADevice* Device)
{
	Using = Device;
	bTrigger = bPulled = false;
	Turn = Sent = Device ? Device->Aim : FVector2f::ZeroVector;
}

void UOperatorComponent::Look(FVector2D Degrees)
{
	if (IsValid(Using))
	{
		Turn = Using->Clamp(Turn + FVector2f(Degrees));
	}
}

void UOperatorComponent::AimAt(const FVector& Point)
{
	if (IsValid(Using))
	{
		Turn = Using->TurnTo(Point - Using->GetEye());
	}
}

void UOperatorComponent::Leave()
{
	if (Using)
	{
		bTrigger = false;
		ServerUse(nullptr);
	}
}

void UOperatorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APlayerController* Player = GetPlayer();
	if (GetOwner()->HasAuthority() && Using)
	{
		// Shot to pieces, woke up elsewhere, walked off, taken out of storage...
		if (!IsValid(Using) || IsAwake() != bTookAwake || !WhyNot(*Using).IsEmpty())
		{
			Release();
		}
		else if (Player && Player->GetViewTarget() != Using)
		{
			Player->SetViewTarget(Using); // a new body took the view
		}
	}
	if (!Player || !Player->IsLocalController())
	{
		return;
	}
	Confirm = FMath::Max(0.f, Confirm - DeltaTime / 0.18f);
	const Content::FWeaponSpec* Gun = IsValid(Using) ? Using->GetGun() : nullptr;
	if (!Gun)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bTrigger && Using->Rounds > 0 && Now >= NextShot && (Gun->bAutomatic || !bPulled))
	{
		bPulled = true;
		NextShot = Now + Gun->IntervalSec;
		Sent = Turn;
		const FVector Direction = Using->DirectionOf(Turn);
		Using->ShowShot(Direction, true);
		ServerFire(Turn, Shots::SeenTime(*GetWorld(), nullptr, Using->GetEye(), Direction));
	}
	bPulled &= bTrigger;
	if (Now >= NextAim && !Turn.Equals(Sent, 0.05f))
	{
		NextAim = Now + 0.05;
		Sent = Turn;
		ServerAim(Turn);
	}
}
