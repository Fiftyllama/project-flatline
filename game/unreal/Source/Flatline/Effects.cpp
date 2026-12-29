#include "Effects.h"

#include "Art.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FlatlineAudio.h"
#include "FlatlineCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Flatline;

namespace
{
	constexpr int32 PoolSize = 260;
	constexpr int32 LightCount = 6;
	constexpr float LightSec = 0.055f;
	float Any(float Low, float High) { return FMath::FRandRange(Low, High); }
}

UFlatlineEffects* UFlatlineEffects::Get(const UWorld& World)
{
	return World.GetSubsystem<UFlatlineEffects>();
}

bool UFlatlineEffects::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && !IsRunningDedicatedServer();
}

void UFlatlineEffects::MakeHolder()
{
	if (!Holder)
	{
		Holder = GetWorld()->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
}

UFlatlineEffects::FBit& UFlatlineEffects::Throw(const TCHAR* Model, ELook Look, const FLinearColor& Color, const FVector& At, const FRotator& Turn, const FVector& Speed, float Life, const FVector& From, const FVector& To)
{
	MakeHolder();
	if (Bits.Num() < PoolSize)
	{
		Bits.AddDefaulted();
		Bits.Last().Part = Art::Add(*Holder, Holder->GetRootComponent(), Model);
		Bits.Last().Part->SetUsingAbsoluteLocation(true);
		Bits.Last().Part->SetUsingAbsoluteRotation(true);
		Bits.Last().Part->SetUsingAbsoluteScale(true);
		Bits.Last().Part->SetCastShadow(false);
		Parts.Add(Bits.Last().Part);
		Next = Bits.Num() - 1;
	}
	FBit& Bit = Bits[Next];
	Next = (Next + 1) % PoolSize;
	UStaticMeshComponent* Part = Bit.Part;
	Bit = FBit();
	Bit.Part = Part;
	Bit.At = At;
	Bit.Turn = Turn;
	Bit.Speed = Speed;
	Bit.Spin = FVector::ZeroVector;
	Bit.Life = Life;
	Bit.From = From;
	Bit.To = To;
	Part->SetStaticMesh(Art::Mesh(Model));
	const TCHAR* Material = Look == ELook::Glow ? TEXT("/Game/Art/M_Glow.M_Glow") : Look == ELook::Puff ? TEXT("/Game/Art/M_Puff.M_Puff") : TEXT("/Game/Art/M_Retro.M_Retro");
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Material), Holder);
	if (Look == ELook::Solid)
	{
		Paint->SetVectorParameterValue(TEXT("State"), Color);
	}
	else
	{
		Paint->SetVectorParameterValue(TEXT("Color"), Color);
	}
	Part->SetMaterial(0, Paint);
	Part->SetVisibility(true);
	Part->SetWorldTransform(FTransform(Turn, At, From));
	return Bit;
}

void UFlatlineEffects::Light(const FVector& At, float Strength)
{
	if (Lights.Num() < LightCount)
	{
		UPointLightComponent* New = NewObject<UPointLightComponent>(Holder);
		New->SetMobility(EComponentMobility::Movable);
		New->SetUsingAbsoluteLocation(true);
		New->SetCastShadows(false);
		New->SetLightColor(FLinearColor(1, 0.62f, 0.3f));
		New->SetAttenuationRadius(1100);
		New->SetIntensityUnits(ELightUnits::Candelas);
		New->SetupAttachment(Holder->GetRootComponent());
		New->RegisterComponent();
		Lights.Add(New);
		LightAges.Add(0);
		NextLight = Lights.Num() - 1;
	}
	Lights[NextLight]->SetWorldLocation(At);
	Lights[NextLight]->SetIntensity(Strength);
	Lights[NextLight]->SetVisibility(true);
	LightAges[NextLight] = 0;
	NextLight = (NextLight + 1) % LightCount;
}

void UFlatlineEffects::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	for (FBit& Bit : Bits)
	{
		if (Bit.Life <= 0)
		{
			continue;
		}
		Bit.Age += DeltaTime;
		if (Bit.Age >= Bit.Life)
		{
			Bit.Life = 0;
			Bit.Part->SetVisibility(false);
			continue;
		}
		const float Share = Bit.Age / Bit.Life;
		if (!Bit.Speed.IsZero() || Bit.Gravity > 0)
		{
			Bit.Speed.Z -= Bit.Gravity * DeltaTime;
			Bit.Speed *= FMath::Exp(-Bit.Drag * DeltaTime);
			const FVector To = Bit.At + Bit.Speed * DeltaTime;
			FHitResult Hit;
			if (Bit.bRests && GetWorld()->LineTraceSingleByChannel(Hit, Bit.At, To - FVector(0, 0, 1), ECC_Visibility))
			{
				// One small hop, then it lies still.
				Bit.At = Hit.ImpactPoint + Hit.ImpactNormal;
				const bool bHop = Bit.Speed.Size() > 160;
				Bit.Speed = bHop ? Bit.Speed.MirrorByVector(Hit.ImpactNormal) * 0.32 : FVector::ZeroVector;
				Bit.Spin *= bHop ? 0.6 : 0;
				if (!bHop)
				{
					Bit.Gravity = 0;
					Bit.Turn.Pitch = Bit.Turn.Roll = 0;
				}
				else
				{
					Sounds::PlayAt(GetWorld(), Sounds::ECue::Case, Bit.At, Any(0.9f, 1.15f), 0.6f);
				}
			}
			else
			{
				Bit.At = To;
			}
			Bit.Turn += FRotator(Bit.Spin.Y, Bit.Spin.Z, Bit.Spin.X) * DeltaTime;
		}
		Bit.Part->SetWorldTransform(FTransform(Bit.Turn, Bit.At, FMath::Lerp(Bit.From, Bit.To, Bit.bFades ? FMath::Sqrt(Share) : Share)));
		if (Bit.bFades)
		{
			CastChecked<UMaterialInstanceDynamic>(Bit.Part->GetMaterial(0))->SetScalarParameterValue(TEXT("Solid"), 1 - Share * Share);
		}
	}
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		LightAges[i] += DeltaTime;
		if (LightAges[i] > LightSec && Lights[i]->IsVisible())
		{
			Lights[i]->SetVisibility(false);
		}
	}
}

// ---- What happens ----

void UFlatlineEffects::Muzzle(const FVector& At, const FVector& Way, float Size, bool bOwn)
{
	const float Seen = bOwn ? 0.5f : 1.f;
	FRotator Turn = Way.Rotation();
	Turn.Roll = Any(0, 120);
	const FVector Big = FVector(Any(0.8f, 1.25f), Any(0.8f, 1.2f), Any(0.8f, 1.2f)) * Size * Seen;
	Throw(TEXT("flash"), ELook::Glow, FLinearColor(1, 0.55f, 0.18f), At, Turn, FVector::ZeroVector, 0.045f, Big, Big * 0.6f);
	Turn.Roll += 45;
	Throw(TEXT("flash"), ELook::Glow, FLinearColor(1, 0.9f, 0.65f), At, Turn, FVector::ZeroVector, 0.03f, Big * 0.55f, Big * 0.4f);
	// Your own is under and ahead of the barrel: it throws no shadows, so it would shine through the gun onto the stock at your cheek.
	Light(bOwn ? At + Way * 45 - FVector(0, 0, 25) : At + Way * 20, 45 * Size);
	for (int32 i = 0; i < 2; ++i)
	{
		FBit& Smoke = Throw(TEXT("puff"), ELook::Puff, FLinearColor(0.2f, 0.19f, 0.18f), At + Way * (8 + 10 * i), FRotator(Any(0, 360), Any(0, 360), 0), Way * Any(60, 190) * Size + FVector(Any(-12, 12), Any(-12, 12), 24), Any(0.25f, 0.5f), FVector(0.12f * Size), FVector(0.75f * Size));
		Smoke.Drag = 5;
		Smoke.bFades = true;
	}
}

UStaticMeshComponent* UFlatlineEffects::TakeStreak()
{
	if (FreeStreaks.Num())
	{
		return FreeStreaks.Pop(EAllowShrinking::No);
	}
	MakeHolder();
	UStaticMeshComponent* Streak = Art::Add(*Holder, Holder->GetRootComponent(), TEXT("shell"));
	Streak->SetUsingAbsoluteLocation(true);
	Streak->SetUsingAbsoluteRotation(true);
	Streak->SetUsingAbsoluteScale(true);
	Streak->SetCastShadow(false);
	Streak->SetVisibility(false);
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/M_Glow.M_Glow")), Holder);
	Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, 0.16f, 0.03f)); // red phosphorus; more would turn white against the sky
	Paint->SetScalarParameterValue(TEXT("Power"), 1.8f);
	Streak->SetMaterial(0, Paint);
	Streaks.Add(Streak);
	return Streak;
}

void UFlatlineEffects::DropStreak(UStaticMeshComponent& Streak)
{
	Streak.SetVisibility(false);
	FreeStreaks.Add(&Streak);
}

void UFlatlineEffects::Impact(const FVector& From, const FVector& At, float Size)
{
	const FVector Way = (At - From).GetSafeNormal();
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, At - Way * 30, At + Way * 30, ECC_Visibility))
	{
		return;
	}
	const FVector Out = Hit.ImpactNormal;
	const FString Material = Hit.GetComponent() && Hit.GetComponent()->GetMaterial(0) ? Hit.GetComponent()->GetMaterial(0)->GetName() : FString();
	const bool bSoft = Out.Z > 0.7 || Material.Contains(TEXT("Mud"));
	const bool bMetal = Material.Contains(TEXT("Tin")) || (Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("Metal")));
	const FLinearColor Dust = bSoft ? FLinearColor(0.085f, 0.062f, 0.04f) : bMetal ? FLinearColor(0.14f, 0.13f, 0.12f) : FLinearColor(0.27f, 0.24f, 0.2f);
	for (int32 i = 0; i < (bMetal ? 1 : 4); ++i)
	{
		FBit& Cloud = Throw(TEXT("puff"), ELook::Puff, Dust * Any(0.8f, 1.2f), At + Out * 3, FRotator(Any(0, 360), Any(0, 360), 0), (Out + FMath::VRand() * 0.45f) * Any(90, 330) * Size, Any(0.35f, 0.85f), FVector(0.2f), FVector(Any(1.3f, 2.4f) * Size));
		Cloud.Drag = 4.5f;
		Cloud.Gravity = bSoft ? 160 : 40;
		Cloud.bFades = true;
	}
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector Fly = (Out * 1.1f + FMath::VRand() * 0.8f) * Any(170, 520);
		FBit& Bit = bMetal ? Throw(TEXT("chip"), ELook::Glow, FLinearColor(1, 0.6f, 0.2f), At + Out * 2, Fly.Rotation(), Fly * 1.6f, Any(0.12f, 0.3f), FVector(5, 0.5f, 0.5f), FVector(1, 0.2f, 0.2f))
			: Throw(TEXT("chip"), ELook::Solid, (Dust * 0.9f).CopyWithNewOpacity(1), At + Out * 2, FRotator(Any(0, 360), Any(0, 360), 0), Fly, Any(0.5f, 1.1f), FVector(Any(0.8f, 2.6f)), FVector(0.5f));
		Bit.Gravity = 980;
		Bit.Spin = FMath::VRand() * 900;
	}
	if (!bSoft)
	{
		FRotator Turn = Out.Rotation();
		Turn.Roll = Any(0, 360);
		Throw(TEXT("hole"), ELook::Solid, FLinearColor(0, 0, 0, 0), At + Out * 0.4f, Turn, FVector::ZeroVector, 25, FVector(Any(0.7f, 1.1f) * Size), FVector(0.7f * Size));
	}
	Sounds::PlayAt(GetWorld(), bMetal ? Sounds::ECue::Metal : bSoft ? Sounds::ECue::Dirt : Sounds::ECue::Surface, At, Any(0.88f, 1.12f));
}

void UFlatlineEffects::Blood(const FVector& At, const FVector& Way)
{
	for (int32 i = 0; i < 4; ++i)
	{
		FBit& Mist = Throw(TEXT("puff"), ELook::Puff, FLinearColor(0.16f, 0.008f, 0.006f) * Any(0.7f, 1.3f), At, FRotator(Any(0, 360), Any(0, 360), 0), (Way * Any(-0.3f, 1) + FMath::VRand() * 0.5f) * Any(60, 230), Any(0.2f, 0.45f), FVector(0.15f), FVector(Any(0.6f, 1.3f)));
		Mist.Drag = 5;
		Mist.Gravity = 300;
		Mist.bFades = true;
	}
	for (int32 i = 0; i < 5; ++i)
	{
		FBit& Drop = Throw(TEXT("chip"), ELook::Solid, FLinearColor(0.12f, 0.004f, 0.003f, 1), At, FMath::VRand().Rotation(), (Way + FMath::VRand() * 0.6f) * Any(100, 420), Any(0.5f, 0.9f), FVector(Any(0.8f, 1.8f)), FVector(0.6f));
		Drop.Gravity = 980;
	}
}

void UFlatlineEffects::Case(const FVector& At, const FQuat& Turn, const FVector& Push, float Size)
{
	FBit& Shell = Throw(TEXT("shell"), ELook::Solid, FLinearColor(0, 0, 0, 0), At, Turn.Rotator(), Push, 9, FVector(Size), FVector(Size));
	Shell.Gravity = 980;
	Shell.bRests = true;
	Shell.Spin = FVector(Any(-300, 300), Any(500, 1100), Any(-700, 700));
}
