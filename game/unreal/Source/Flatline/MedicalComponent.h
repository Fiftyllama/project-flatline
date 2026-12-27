#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Patient.h"
#include "MedicalComponent.generated.h"

/** What anyone can see by looking (medical-system-v1.md 11.2). Arrest and unconsciousness look the same from here. */
USTRUCT()
struct FVisibleBody
{
	GENERATED_BODY()

	UPROPERTY() bool bConscious = true;
	UPROPERTY() bool bFellForward = false;
	UPROPERTY() uint8 Bleeding = 0;   // one bit per region
	UPROPERTY() uint8 Dressed = 0;
	UPROPERTY() uint8 Tourniquet = 0;
	UPROPERTY() uint8 Disabled = 0;
	UPROPERTY() uint8 Splinted = 0;
	UPROPERTY() uint8 Missing = 0;
	UPROPERTY() uint8 Arterial = 0;   // open arterial bleed: spurting, visible to anyone

	bool operator==(const FVisibleBody& O) const
	{
		return bConscious == O.bConscious && bFellForward == O.bFellForward && Bleeding == O.Bleeding && Dressed == O.Dressed
			&& Tourniquet == O.Tourniquet && Disabled == O.Disabled && Splinted == O.Splinted && Arterial == O.Arterial && Missing == O.Missing;
	}
};

/** Sent to the owning player only. Whole numbers, so the client predicts movement from the same values the server uses. */
USTRUCT()
struct FOwnVitals
{
	GENERATED_BODY()

	UPROPERTY() uint8 Condition = 0;
	UPROPERTY() uint8 OxygenBand = 0;  // 0 normal, 1 blurred, 2 delirious, 3 out
	UPROPERTY() uint8 LegLoad = 0;     // worst leg, percent
	UPROPERTY() uint8 Stamina = 100;
	UPROPERTY() uint8 Arms = 2;
	UPROPERTY() bool bCrawlOnly = false;
	UPROPERTY() bool bExhausted = false;
	UPROPERTY() bool bSedated = false;
	UPROPERTY() uint16 Oxygen = 0;
	UPROPERTY() uint16 BloodMl = 0;
	UPROPERTY() uint16 BleedMlMin = 0;
	UPROPERTY() uint16 WindowSec = 0;
	UPROPERTY() uint8 Pain = 0;

	const Flatline::Medical::FPainTier& GetPainTier() const;
};

/** Bridges the server-only physiology core to the actor: ticks it, feeds it hits, replicates only what each player may know. */
UCLASS()
class FLATLINE_API UMedicalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMedicalComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. */
	void TakeHit(const Flatline::Medical::FHit& Hit, bool bFromBehind);
	/** Server only: the way every treatment reaches the body. */
	void Treat(TFunctionRef<void(Flatline::Medical::FPatient&)> Action);
	/** Server only, live tuning: carry on under the current tables. */
	void UseCurrentTables();
	/** Server only, development range: a fresh body. */
	void ResetBody();
	/** Server only: called every frame by whoever is treating this body. */
	void NoteTreated(bool bCutting) { bTreated = true; bCut |= bCutting; }
	/** Load test: time spent in here by all soldiers, s. */
	static inline double Spent = 0;
	/** Server only. Null on clients: they never hold the full physiology. */
	const Flatline::Medical::FPatient* GetPatient() const { return Patient.GetPtrOrNull(); }

	const FVisibleBody& GetVisible() const { return Visible; }
	const FOwnVitals& GetVitals() const { return Vitals; }
	bool IsConscious() const { return Visible.bConscious; }

private:
	void Publish(bool bNow);

	UPROPERTY(Replicated) FVisibleBody Visible;
	UPROPERTY(Replicated) FOwnVitals Vitals;

	TOptional<Flatline::Medical::FPatient> Patient;
	double NextPublish = 0;
	bool bTreated = false;
	bool bCut = false;
};
