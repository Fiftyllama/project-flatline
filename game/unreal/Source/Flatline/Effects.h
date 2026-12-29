#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Effects.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** Flashes, tracers, dust, blood, sparks and spent cases. Small models moved by hand, from a fixed pool. Not on a dedicated server. */
UCLASS()
class UFlatlineEffects : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UFlatlineEffects* Get(const UWorld& World);
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UFlatlineEffects, STATGROUP_Tickables); }

	/** Size 1 is a rifle. bOwn: seen from right behind the gun, where a full flash would hide everything. */
	void Muzzle(const FVector& At, const FVector& Way, float Size, bool bOwn = false);
	/** A glowing streak for a bullet to carry along; give it back when the bullet is spent. */
	UStaticMeshComponent* TakeStreak();
	void DropStreak(UStaticMeshComponent& Streak);
	/** Looks up what was hit there and throws up dust, chips or sparks. */
	void Impact(const FVector& From, const FVector& At, float Size);
	void Blood(const FVector& At, const FVector& Way);
	void Case(const FVector& At, const FQuat& Turn, const FVector& Push, float Size);

private:
	struct FBit
	{
		TObjectPtr<UStaticMeshComponent> Part;
		FVector At, Speed, Spin;
		FRotator Turn;
		FVector From, To;    // size at the start and end
		float Age = 0, Life = 0, Gravity = 0, Drag = 0;
		bool bFades = false, bRests = false;
	};
	enum class ELook : uint8 { Solid, Glow, Puff };

	FBit& Throw(const TCHAR* Model, ELook Look, const FLinearColor& Color, const FVector& At, const FRotator& Turn, const FVector& Speed, float Life, const FVector& From, const FVector& To);
	void Light(const FVector& At, float Strength);
	void MakeHolder();

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Streaks; // every one made
	TArray<UStaticMeshComponent*> FreeStreaks;

	TArray<FBit> Bits;
	int32 Next = 0;
	UPROPERTY() TObjectPtr<AActor> Holder;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> Lights;
	TArray<float> LightAges;
	int32 NextLight = 0;
};
