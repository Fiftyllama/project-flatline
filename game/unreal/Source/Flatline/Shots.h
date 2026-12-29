#pragma once

#include "CoreMinimal.h"
#include "MedicalTables.h"
#include "Subsystems/WorldSubsystem.h"
#include "Shots.generated.h"

class AFlatlineCharacter;

/** What a bullet does, whoever or whatever fires it. */
namespace Flatline::Shots
{
	/** Server only: a bullet that hurts whatever it meets. Bodies stay rewound to what the shooter saw for its whole flight. OnHit: it struck someone. */
	void Fire(AActor& Shooter, int32 Weapon, const FVector& Origin, const FVector& Direction, double SeenTime, TFunction<void()> OnHit);
	/** Everyone's machine: the same bullet, for the eye and ear only. Muzzle: where it seems to leave the gun on this screen. bOwn: this player fired it. */
	void Show(AActor& Shooter, int32 Weapon, const FVector& Origin, const FVector& Direction, const FVector& Muzzle, bool bOwn);
	/** Someone else's shot is heard, and its flash seen. */
	void Hear(UWorld& World, int32 Weapon, const FVector& Origin, const FVector& Direction, const FVector& Muzzle);
	/** Client: server time of the body nearest to the line of fire, as shown here. */
	double SeenTime(const UWorld& World, const AActor* Self, const FVector& Origin, const FVector& Direction);
}

/** Every bullet in the air. Not actors and not replicated: a shot is sent once, and each machine flies it along the same path. */
UCLASS()
class UBullets : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBullets, STATGROUP_Tickables); }

	struct FBullet
	{
		TWeakObjectPtr<AActor> Shooter;
		int32 Weapon = 0;
		int32 Id = 0;
		FVector Origin, Velocity;
		double Fired = 0;  // when, on this machine's clock
		double Age = 0;    // flown so far
		double Life = 0;
		double Rewind = 0; // server: how far in the past the shooter saw everyone
		TFunction<void()> OnHit;
		bool bReal = false;   // decides hits; otherwise only for show
		bool bOwn = false;
		bool bPassed = false; // already whipped past this player
		FVector Aside = FVector::ZeroVector; // from the true path to the muzzle; the streak closes in on the path
		TWeakObjectPtr<class UStaticMeshComponent> Streak; // tracers only
		// The body it came closest to, for the log
		double NearestCm = 1e9;
		FVector Nearest = FVector::ZeroVector;
		double NearestAge = 0;
		double NearestStride = 0;
		double NearestSpeed = 0; // sideways, for the test logs
	};
	void Add(FBullet&& Bullet, const FVector& Direction);

private:
	/** False when it is spent. */
	bool Fly(FBullet& Bullet, double Now);

	TArray<FBullet> Bullets;
	TMap<TWeakObjectPtr<AActor>, int32> Shown; // shots seen from each gun, to pick its tracers
	int32 RealCount = 0, OwnCount = 0;
};
