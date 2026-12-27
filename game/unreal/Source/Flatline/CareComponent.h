#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MedicalTables.h"
#include "CareComponent.generated.h"

class AFlatlineCharacter;

namespace Flatline::Medical { class FPatient; }

/** A care action under way. Everyone sees it: a medic at work is visible to both sides. */
USTRUCT()
struct FCareJob
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AFlatlineCharacter> Patient;
	UPROPERTY() uint8 Action = 0;
	UPROPERTY() uint8 Arg = 0;      // wound index or region
	UPROPERTY() FName Item;
	UPROPERTY() double StartedAt = 0; // server time
	UPROPERTY() float Seconds = 0;
};

USTRUCT()
struct FExamDrug
{
	GENERATED_BODY()

	UPROPERTY() FName Drug;
	UPROPERTY() uint8 Units = 0;
	UPROPERTY() uint8 Dose = 0; // 0 safe, 1 overdose, 2 critical
};

USTRUCT()
struct FExamWound
{
	GENERATED_BODY()

	UPROPERTY() uint8 Region = 0;
	UPROPERTY() bool bBurn = false;
	UPROPERTY() bool bArterial = false;
	UPROPERTY() bool bDeep = false;
	UPROPERTY() bool bPacked = false;
	UPROPERTY() bool bDressed = false;
};

/**
 * What one examiner has learned about one patient (medical-system-v1.md 11.2). Built on the server, so a client never
 * receives anything its player has not looked at, felt for or scanned.
 */
USTRUCT()
struct FExamReport
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AFlatlineCharacter> Patient;

	// By looking
	UPROPERTY() TArray<FExamWound> Wounds;
	UPROPERTY() uint8 Fractured = 0; // one bit per region
	UPROPERTY() uint8 Splinted = 0;
	UPROPERTY() uint8 Tourniquet = 0;
	UPROPERTY() uint8 Disabled = 0;
	UPROPERTY() uint8 Missing = 0;   // lost limbs
	UPROPERTY() uint8 OldDamage = 0; // damage without a wound
	UPROPERTY() bool bResponsive = true;
	UPROPERTY() uint8 Opened = 0;    // surgical incisions; organs in an open region are seen directly
	UPROPERTY() bool bOnTable = false;
	UPROPERTY() uint8 FlinchPercent = 0; // only filled in on the table

	// By touch: 0 not checked, 1 pulse and breathing, 2 none
	UPROPERTY() uint8 Pulse = 0;

	// By scanner, as of the last scan
	UPROPERTY() bool bScanned = false;
	UPROPERTY() uint16 BloodMl = 0;
	UPROPERTY() uint16 BleedMlMin = 0;
	UPROPERTY() uint16 Oxygen = 0;
	UPROPERTY() uint16 Toxin = 0;
	UPROPERTY() uint16 WindowSec = 0;
	UPROPERTY() FName BloodType;
	UPROPERTY() TArray<uint8> OrganDamage;
	UPROPERTY() uint8 OrgansLost = 0;
	UPROPERTY() uint8 OrgansMissing = 0; // taken out; also counted as lost
	UPROPERTY() TArray<FExamDrug> Drugs;
};

/** Examining and treating. All rules run on the server; the client asks and shows. */
UCLASS()
class FLATLINE_API UCareComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	using EAction = Flatline::Content::ECareAction;

	UCareComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Within reach and not behind a wall. Used on both sides. */
	bool CanReach(const AFlatlineCharacter* Patient) const;
	/** The body in front of the player, or null. */
	AFlatlineCharacter* FindPatient() const;

	/** Actions the patient feels as surgery. */
	static bool IsCutting(uint8 Action) { return Action == static_cast<uint8>(EAction::Open) || Action == static_cast<uint8>(EAction::RepairOrgan)
		|| Action == static_cast<uint8>(EAction::RemoveOrgan) || Action == static_cast<uint8>(EAction::ReplaceOrgan)
		|| IsLimbSurgery(Action) || Action == static_cast<uint8>(EAction::RepairWound); }
	static bool IsLimbSurgery(uint8 Action) { return Action == static_cast<uint8>(EAction::RemoveLimb) || Action == static_cast<uint8>(EAction::AttachLimb); }

	bool IsBusy() const { return Job.Patient != nullptr; }
	const FCareJob& GetJob() const { return Job; }
	float GetProgress() const;
	const FExamReport& GetExam() const { return Exam; }
	const FString& GetNote() const { return Note; }

	UFUNCTION(Server, Reliable) void ServerExamine(AFlatlineCharacter* Patient);
	UFUNCTION(Server, Reliable) void ServerStart(AFlatlineCharacter* Patient, uint8 Action, uint8 Arg, FName Item);
	UFUNCTION(Server, Reliable) void ServerCancel();

	/** Server only. */
	void Stop(const FString& Why);

private:
	/** Empty if allowed, otherwise the reason to show. */
	FString WhyNot(const AFlatlineCharacter* Patient, EAction Action, uint8 Arg, FName Item) const;
	void Apply();
	void SendExam();
	void SeeOrgan(const Flatline::Medical::FPatient& Body, int32 Organ);
	double ServerNow() const;
	AFlatlineCharacter* GetCharacter() const;

	UFUNCTION(Client, Reliable) void ClientExam(const FExamReport& NewExam);
	UFUNCTION(Client, Reliable) void ClientNote(const FString& NewNote);

	UPROPERTY(Replicated) FCareJob Job;
	UPROPERTY() FExamReport Exam;
	FString Note;
	FVector JobFrom = FVector::ZeroVector;
	FVector JobTo = FVector::ZeroVector;
	double NextExam = 0;
};
