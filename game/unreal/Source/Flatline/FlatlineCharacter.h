#pragma once

#include "CoreMinimal.h"
#include "Anatomy.h"
#include "BodyMotion.h"
#include "FlatlineMovement.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "FlatlineCharacter.generated.h"

class UCameraComponent;
class UCareComponent;
class UHaulComponent;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UMedicalComponent;
class UPackComponent;
class UStaticMeshComponent;
class UWeaponComponent;
struct FInputActionValue;

/** Things to wear, as bits. */
namespace EGear { inline constexpr uint8 Vest = 1, Helmet = 2, Pack = 4; }

/** Flags for ServerHurt. */
namespace EHurt { inline constexpr uint8 Bone = 1, Artery = 2, Arrest = 4, Lung = 8, Brain = 16, Blast = 32, Extract = 64; }

/** A soldier: player, or uncontrolled training casualty. The body it shows is the body bullets are tested against. */
UCLASS()
class FLATLINE_API AFlatlineCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AFlatlineCharacter(const FObjectInitializer& Init);
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void PawnClientRestart() override;
	virtual void PossessedBy(AController* NewController) override;
	/** Somebody else watching this soldier sees them from outside. */
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	/** A body that is down or being moved does not turn with its player's view. */
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFlatlineMovement* GetFlatlineMovement() const { return CastChecked<UFlatlineMovement>(GetCharacterMovement()); }
	UMedicalComponent* GetMedical() const { return Medical; }
	UWeaponComponent* GetWeapon() const { return Weapon; }
	UPackComponent* GetPack() const { return Pack; }
	UCareComponent* GetCare() const { return Care; }
	UHaulComponent* GetHaul() const { return Haul; }

	/** Where the eyes are for the current pose. */
	FVector GetEyeLocation() const;
	/** Look direction. Not GetBaseAimRotation: with a controller that reads the camera, which follows this. */
	FRotator GetLookRotation() const { return Controller ? Controller->GetControlRotation() : GetBaseAimRotation(); }
	/** View rotation including the lean's roll. */
	FRotator GetViewRoll() const;
	/** Where the weapon points: the view plus the free-aim offset. */
	FVector GetAimDirection() const;
	/** Free aim plus the tremble of pain. */
	FVector2D GetAimOffset() const;

	/** Radians, screen axes. Splits a turn between the bounded free aim and the view. */
	void Turn(FVector2D Radians);
	/** A real displacement of the aim, for one-armed fire. */
	void KickAim(FVector2D Degrees);

	const Flatline::Medical::FBodyPose& GetPose() const { return Pose; }
	const FBodyMotion& GetMotion() const { return Motion; }
	/** From FBodyMotion: where the arms and legs are. */
	void SetLimbs(const Flatline::Medical::FBodyPose& Limbs) { Pose = Limbs; }
	/** Server time of what this body is doing as shown here, the same moment its position is from. */
	double GetBodyTime() const;
	double GetServerStride() const { return SentStride * UE_DOUBLE_TWO_PI / 256; }
	/** Server only: the pose at an earlier server time, for lag compensation. */
	Flatline::Medical::FBodyPose GetPoseAt(double ServerTime) const;

	/** On another player's machine: the server time of the position currently shown. */
	double GetShownServerTime() const;
	virtual void OnRep_ReplicatedMovement() override;

	/** Near miss: brief sound and peripheral shading, never a wound or an aim shift. */
	void Suppress();
	float GetSuppression() const { return Suppression; }

	UFUNCTION(Client, Reliable) void ClientStruck();
	/** Blood is only ever shown on the server's word, so it never promises a hit that did not count. */
	UFUNCTION(NetMulticast, Unreliable) void MulticastBlood(FVector_NetQuantize At, FVector_NetQuantizeNormal Way);
	UFUNCTION(Server, Reliable) void ServerSetLean(int8 NewLean);
	/** While unconscious: watch the next conscious soldier, or go back to your own dark. */
	UFUNCTION(Server, Reliable) void ServerWatchNext();
	/** On the player's own machine: who they watch while unconscious, or null. */
	const AFlatlineCharacter* GetWatched() const;
	UFUNCTION(Server, Reliable) void ServerResetRange();
	/** Development only: injure this soldier for tests and practice. */
	UFUNCTION(Server, Reliable) void ServerHurt(AFlatlineCharacter* Target, uint8 Region, float Damage, uint8 Flags);
	/** Development only: puts a soldier's feet somewhere, for tests on a large map. */
	UFUNCTION(Server, Reliable) void ServerPlace(AFlatlineCharacter* Target, FVector Feet);
	/** Development only: every machine re-reads its data tables. */
	UFUNCTION(Server, Reliable) void ServerReloadTables();
	UFUNCTION(NetMulticast, Reliable) void MulticastReloadTables();

	void ResetSoldier();
	/** Development only: blows a limb off the body in front, or off yourself. */
	void LoseLimb();
	/** Development only: takes the brain out of the body in front, or your own. */
	void LoseBrain();

	/** 1 or 2; 0 on the training range. A body belongs to whoever's brain is in it. */
	uint8 GetSide() const { return Side; }
	/** Server only: a new body before it has a player. */
	void SetBodySide(uint8 NewSide) { Side = NewSide; }
	/** The round has started: development shortcuts that would undo it are off. */
	bool IsInRound() const;
	/** In a round, roles are chosen once, at your own base. */
	bool CanChooseRole() const;

	/** Its player lost the connection: it stays as it is, inactive, until they return. */
	bool IsAbsent() const { return !AbsentName.IsEmpty(); }
	const FString& GetAbsentName() const { return AbsentName; }
	uint8 GetAbsentSquad() const { return AbsentSquad; }
	/** Server only. An empty name: someone is back. */
	void SetAbsent(const FString& Name, const FString& Token, uint8 Squad);
	/** Server only. */
	FString AbsentToken;
	double AbsentSince = 0;

	/** Where this soldier's gun fires from on this player's screen. */
	FVector GetShownMuzzle() const;
	/** Which of the side's people this body is; looks only. */
	uint8 GetPerson() const { return Person; }
	/** Gear worn over the clothes, one bit each in the order of EGear. Looks only until there are items for it. */
	uint8 GetWorn() const { return Worn; }
	void SetWorn(uint8 NewWorn) { Worn = NewWorn; }

	/** Development only: how far the shown hands are from what they should be holding, cm. */
	FString GetShownReach() const;

	/** Training casualty that walks side to side. Server only. */
	bool bPatrol = false;

private:
	void UpdatePose(float DeltaSeconds);
	void UpdateView(float DeltaSeconds);
	void UpdateBody(float DeltaSeconds);
	void BuildInput();
	void SetLean(int8 NewLean);
	UFUNCTION() void OnRep_Stance();

	class AFlatlineHUD* GetMenu() const;
	void Haulage(bool bCarry);
	/** What this player controls a turret or camera with, while they do. */
	class UOperatorComponent* GetRemote() const;
	/** Beside one: take or leave it. Unconscious: the side's next one. */
	void UseDevice();
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnLean(const FInputActionValue& Value);
	void OnCrouch();
	void OnProne();
	void OnJumpPressed();

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UMedicalComponent> Medical;
	UPROPERTY() TObjectPtr<UWeaponComponent> Weapon;
	UPROPERTY() TObjectPtr<UPackComponent> Pack;
	UPROPERTY() TObjectPtr<UCareComponent> Care;
	UPROPERTY() TObjectPtr<UHaulComponent> Haul;
	UPROPERTY() TObjectPtr<class USoldierLook> Shape;
	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TMap<FName, TObjectPtr<UInputAction>> Actions;

	UPROPERTY(ReplicatedUsing = OnRep_Stance) EStance RemoteStance = EStance::Stand;
	UPROPERTY(Replicated) int8 Lean = 0;
	UPROPERTY(Replicated) uint8 Side = 0;
	UPROPERTY(Replicated) uint8 Person = 0;
	UPROPERTY(Replicated) uint8 Worn = 0;
	UPROPERTY(Replicated) uint8 SentStride = 0; // where in a step the legs are, for everyone else
	UPROPERTY(Replicated) FString AbsentName;
	UPROPERTY(Replicated) uint8 AbsentSquad = 0;

	struct FPoseSample { double Time; Flatline::Medical::FBodyPose Pose; };
	TArray<FPoseSample> History;
	Flatline::Medical::FBodyPose Pose;
	FBodyMotion Motion;
	float EyeHeight = 162;
	FVector2D AimOffset = FVector2D::ZeroVector;
	float Suppression = 0;
	float StepDistance = 0;
	FTransform SpawnTransform;
	double ShownStamp = 0;
	double ShownSince = 0;
};
