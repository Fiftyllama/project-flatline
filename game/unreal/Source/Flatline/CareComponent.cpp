#include "CareComponent.h"

#include "Brain.h"
#include "EngineUtils.h"
#include "Flatline.h"
#include "FlatlineCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "HaulComponent.h"
#include "MedicalComponent.h"
#include "Net/UnrealNetwork.h"
#include "PackComponent.h"

using namespace Flatline;
using namespace Flatline::Medical;

namespace
{
	constexpr double ExamInterval = 0.25;

	bool IsLimb(uint8 Region)
	{
		return Region >= static_cast<uint8>(ERegion::ArmL) && Region <= static_cast<uint8>(ERegion::LegR);
	}
}

UCareComponent::UCareComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UCareComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UCareComponent, Job);
}

AFlatlineCharacter* UCareComponent::GetCharacter() const
{
	return CastChecked<AFlatlineCharacter>(GetOwner());
}

double UCareComponent::ServerNow() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float UCareComponent::GetProgress() const
{
	return IsBusy() && Job.Seconds > 0 ? FMath::Clamp((ServerNow() - Job.StartedAt) / Job.Seconds, 0.0, 1.0) : 0;
}

bool UCareComponent::CanReach(const AFlatlineCharacter* Patient) const
{
	const AFlatlineCharacter* Me = GetCharacter();
	if (!IsValid(Patient))
	{
		return false;
	}
	if (Patient == Me)
	{
		return true;
	}
	const FVector Hands = Me->GetPose().Feet + FVector(0, 0, Patient->GetHaul()->GetTable() ? 125 : 40);
	const FVector Body = Patient->GetPose().Feet + FVector(0, 0, 40);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FlatlineReach), false, Me);
	return FVector::Dist(Hands, Body) < Content::GetMedicalTables()->CareReachCm && !GetWorld()->LineTraceTestByChannel(Hands, Body, ECC_Visibility, Params);
}

AFlatlineCharacter* UCareComponent::FindPatient() const
{
	const AFlatlineCharacter* Me = GetCharacter();
	const FVector Eye = Me->GetEyeLocation();
	const FVector Look = Me->GetViewRoll().Vector();
	AFlatlineCharacter* Best = nullptr;
	double BestScore = 0.55; // about 55 degrees off centre
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Me || !CanReach(*It))
		{
			continue;
		}
		// A lying body is long, so test its head and hips.
		const FBodyPose& Pose = It->GetPose();
		const FVector Hips = Pose.Feet + FRotator(0, Pose.Yaw, 0).RotateVector(FVector(-80 * Pose.Lie, 0, 90 * (1 - FMath::Abs(Pose.Lie)) + 15));
		const double Score = FMath::Max(FVector::DotProduct(Look, (Pose.Feet + FVector(0, 0, 20) - Eye).GetSafeNormal()), FVector::DotProduct(Look, (Hips - Eye).GetSafeNormal()));
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = *It;
		}
	}
	return Best;
}

// ---- Rules (server) ----

FString UCareComponent::WhyNot(const AFlatlineCharacter* Patient, EAction Action, uint8 Arg, FName Item) const
{
	const AFlatlineCharacter* Me = GetCharacter();
	const Content::FCareSpec& Spec = Content::GetMedicalTables()->Care[static_cast<int32>(Action)];
	if (!Me->GetMedical()->IsConscious() || Me->GetMedical()->GetVitals().Arms == 0) return TEXT("You can't do that right now");
	if (!CanReach(Patient)) return TEXT("Out of reach");
	if (Me->GetHaul()->IsHauling() || Patient->GetHaul()->GetBearer()) return TEXT("Put the casualty down first");
	if (Me->GetPack()->GetTier() < Spec.Tier) return Spec.Tier >= 3 ? TEXT("Needs a doctor") : TEXT("Needs a corpsman");
	if (!Item.IsNone() && Me->GetPack()->CountUsable(Item) == 0) return TEXT("You don't have that item");

	const FPatient& Body = *Patient->GetMedical()->GetPatient();
	const bool bViable = Body.GetVitalState() != EVitalState::UnviableBody;
	for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
	{
		const FCareJob& Other = It->GetCare()->GetJob();
		if (*It != Me && Other.Patient == Patient && Other.Action == static_cast<uint8>(Action) && Other.Arg == Arg)
		{
			return TEXT("Someone is already doing that");
		}
	}
	const ERegion Region = static_cast<ERegion>(Arg);
	const FString NotNeeded = TEXT("Not needed");
	switch (Action)
	{
	case EAction::Pack:
	case EAction::Dress:
	{
		if (!Body.GetWounds().IsValidIndex(Arg)) return NotNeeded;
		const FWound& Wound = Body.GetWounds()[Arg];
		const bool bNeedsPacking = Wound.bNeedsPacking && !Wound.bPacked;
		if (Wound.bDressed || (Action == EAction::Pack && !bNeedsPacking)) return NotNeeded;
		if (Action == EAction::Dress && Wound.bArterial) return TEXT("An artery is open - it needs suturing");
		return Action == EAction::Dress && bNeedsPacking ? TEXT("Pack the wound first") : FString();
	}
	case EAction::Suture: return Body.GetWounds().IsValidIndex(Arg) && Body.GetWounds()[Arg].bArterial && !Body.GetWounds()[Arg].bDressed ? FString() : NotNeeded;
	case EAction::Tourniquet: return IsLimb(Arg) && !Body.HasTourniquet(Region) ? FString() : NotNeeded;
	case EAction::Release: return IsLimb(Arg) && Body.HasTourniquet(Region) ? FString() : NotNeeded;
	case EAction::Splint: return IsLimb(Arg) && Body.IsFractured(Region) && !Body.IsSplinted(Region) ? FString() : NotNeeded;
	case EAction::SetFracture: return IsLimb(Arg) && Body.IsFractured(Region) ? FString() : NotNeeded;
	case EAction::Check: return Patient != Me ? FString() : NotNeeded;
	case EAction::Scan: return FString();
	case EAction::Cpr:
	case EAction::Defib: return Patient != Me && !Body.IsConscious() ? FString() : NotNeeded;
	case EAction::Medicate:
	{
		const Content::FItemSpec& Medicine = Content::GetMedicalTables()->Items.FindChecked(Item);
		if (Me->GetPack()->GetTier() < Content::GetMedicalTables()->Config.Drugs.FindChecked(Medicine.Drug).Tier) return TEXT("You aren't trained to give that");
		return bViable ? FString() : NotNeeded;
	}
	case EAction::Open:
		if (Patient == Me) return TEXT("You can't operate on yourself");
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		return Arg < NumRegions && FPatient::CanOpen(Region) && !Body.IsOpen(Region) ? FString() : NotNeeded;
	case EAction::RepairOrgan:
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		return Arg < NumOrgans && Body.IsOpen(FPatient::RegionOf(static_cast<EOrgan>(Arg))) && !Body.GetOrgan(static_cast<EOrgan>(Arg)).bMissing && Body.GetOrgan(static_cast<EOrgan>(Arg)).Damage > 0 ? FString() : NotNeeded;
	case EAction::RemoveOrgan:
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		if (Patient == Me) return TEXT("You can't operate on yourself");
		return Arg < NumOrgans && Body.IsOpen(FPatient::RegionOf(static_cast<EOrgan>(Arg))) && !Body.GetOrgan(static_cast<EOrgan>(Arg)).bMissing ? FString() : NotNeeded;
	case EAction::ReplaceOrgan:
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		if (Arg == static_cast<uint8>(EOrgan::Brain))
		{
			const FOrganPart* Brain = Me->GetPack()->FindPart(Item);
			if (Brain && Brain->Damage >= Content::GetMedicalTables()->Config.Organs[Arg].DestroyedAt) return TEXT("That brain is ruined - put it in brain storage first");
		}
		return Arg < NumOrgans && Body.IsOpen(FPatient::RegionOf(static_cast<EOrgan>(Arg))) && Body.GetOrgan(static_cast<EOrgan>(Arg)).bMissing
			&& Content::GetMedicalTables()->Items.FindChecked(Item).Organs.Contains(static_cast<EOrgan>(Arg)) ? FString() : NotNeeded;
	case EAction::RemoveLimb:
	case EAction::AttachLimb:
		if (Patient == Me) return TEXT("You can't operate on yourself");
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		return IsLimb(Arg) && Body.IsMissing(Region) == (Action == EAction::AttachLimb) ? FString() : NotNeeded;
	case EAction::RepairWound:
	{
		if (Patient == Me) return TEXT("You can't operate on yourself");
		if (!Patient->GetHaul()->GetTable()) return TEXT("Needs an operating table");
		if (Arg >= Content::OldDamageArg) return Arg < Content::OldDamageArg + NumRegions && Body.GetOldDamage(static_cast<ERegion>(Arg - Content::OldDamageArg)) > 0 ? FString() : NotNeeded;
		if (!Body.GetWounds().IsValidIndex(Arg)) return NotNeeded;
		return Body.GetWounds()[Arg].bDressed ? FString() : FString(TEXT("Stop the bleeding first"));
	}
	case EAction::Close: return Patient != Me && Arg < NumRegions && Body.IsOpen(Region) ? FString() : NotNeeded;
	case EAction::Transfuse: return bViable ? FString() : NotNeeded;
	default: return NotNeeded;
	}
}

void UCareComponent::ServerStart_Implementation(AFlatlineCharacter* Patient, uint8 Action, uint8 Arg, FName Item)
{
	if (Action >= static_cast<uint8>(EAction::Count) || !Patient)
	{
		return;
	}
	GetCharacter()->GetHaul()->BreakFree();
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const Content::FCareSpec& Spec = Tables.Care[Action];
	if (Spec.bAnyLimb)
	{
		Item = IsLimb(Arg) ? Tables.LimbItem(static_cast<ERegion>(Arg)) : NAME_None;
		if (Item.IsNone())
		{
			return;
		}
	}
	else if (Spec.bAnyBlood || Spec.bAnyDrug || Spec.bAnyOrgan)
	{
		const Content::FItemSpec* Chosen = Tables.Items.Find(Item);
		if (!Chosen || (Spec.bAnyOrgan ? Chosen->Organs.IsEmpty() : (Spec.bAnyBlood ? Chosen->BloodType : Chosen->Drug).IsNone()))
		{
			return;
		}
	}
	else
	{
		Item = Spec.Item;
	}
	const FString Problem = IsBusy() ? TEXT("Already working") : WhyNot(Patient, static_cast<EAction>(Action), Arg, Item);
	if (!Problem.IsEmpty())
	{
		ClientNote(Problem);
		return;
	}
	const FOwnVitals& Vitals = GetCharacter()->GetMedical()->GetVitals();
	// Worst penalty wins: a lost arm or pain, not both.
	const double Slowdown = FMath::Max(Vitals.Arms < 2 ? Tables.OneArmCareMultiplier : 1.0, Vitals.GetPainTier().Handling);
	Job.Patient = Patient;
	Job.Action = Action;
	Job.Arg = Arg;
	Job.Item = Item;
	Job.StartedAt = ServerNow();
	Job.Seconds = (GetCharacter()->GetPack()->GetTier() >= 2 ? Spec.TrainedSeconds : Spec.Seconds) * Slowdown;
	if (Action == static_cast<uint8>(EAction::RepairOrgan) && Patient->GetMedical()->GetPatient()->GetOrgan(static_cast<EOrgan>(Arg)).bDestroyed)
	{
		Job.Seconds *= Tables.DestroyedOrganTime;
	}
	JobFrom = GetCharacter()->GetActorLocation();
	JobTo = Patient->GetActorLocation();
	ClientNote(FString());
}

void UCareComponent::ServerCancel_Implementation()
{
	if (IsBusy())
	{
		Stop(TEXT("Stopped - nothing used"));
	}
}

void UCareComponent::Stop(const FString& Why)
{
	Job = FCareJob();
	ClientNote(Why);
}

void UCareComponent::Apply()
{
	AFlatlineCharacter* Me = GetCharacter();
	const FCareJob Done = Job;
	const EAction Action = static_cast<EAction>(Done.Action);
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	const Content::FCareSpec& Spec = Tables.Care[Done.Action];
	const ERegion Region = static_cast<ERegion>(Done.Arg);

	FString Result = Spec.Name + TEXT(" - done");
	if (IsCutting(Done.Action) && FMath::FRand() < Done.Patient->GetMedical()->GetPatient()->GetFlinchChance())
	{
		// The cause is stated, and it is always the same one: the patient felt it.
		FHit Slip;
		const TArray<FWound>& Wounds = Done.Patient->GetMedical()->GetPatient()->GetWounds();
		Slip.Region = Action == EAction::RepairWound ? (Done.Arg >= Content::OldDamageArg ? static_cast<ERegion>(Done.Arg - Content::OldDamageArg) : Wounds[Done.Arg].Region)
			: Action == EAction::Open || IsLimbSurgery(Done.Action) ? Region : FPatient::RegionOf(static_cast<EOrgan>(Done.Arg));
		Slip.Damage = Tables.FlinchDamage;
		Done.Patient->GetMedical()->TakeHit(Slip, false);
		UE_LOG(LogFlatline, Log, TEXT("CARE medic=%s patient=%s action=%s flinched"), *Me->GetName(), *Done.Patient->GetName(), *Spec.Name);
		Stop(TEXT("The patient felt it and flinched - failed. Give a stronger painkiller or anaesthetic"));
		NextExam = 0;
		return;
	}
	Done.Patient->GetMedical()->Treat([&](FPatient& Body)
	{
		switch (Action)
		{
		case EAction::Pack: Body.PackWound(Done.Arg); break;
		case EAction::Dress: Body.DressWound(Done.Arg); break;
		case EAction::Suture: Body.SutureWound(Done.Arg); break;
		case EAction::Tourniquet: Body.SetTourniquet(Region, true); break;
		case EAction::Release: Body.SetTourniquet(Region, false); break;
		case EAction::Splint: Body.Splint(Region); break;
		case EAction::SetFracture: Body.SetFracture(Region); break;
		case EAction::Cpr: Result = Body.IsCirculating() ? TEXT("There is a pulse - CPR isn't helping") : Body.Cpr() ? TEXT("CPR - bought more time") : TEXT("CPR - holding, no more time gained"); break;
		case EAction::Defib: Result = Body.IsCirculating() ? TEXT("No shock - there is a pulse") : Body.Revive() ? TEXT("Shock - pulse restored") : TEXT("Shock - no response"); break;
		case EAction::Medicate:
		{
			const Content::FItemSpec& Medicine = Tables.Items.FindChecked(Done.Item);
			Body.GiveDrug(Medicine.Drug, Medicine.Dose);
			Result = FString::Printf(TEXT("Gave %s, %.0f units"), *Medicine.Name, Medicine.Dose);
			break;
		}
		case EAction::Open: Body.Open(Region); break;
		case EAction::RepairOrgan: Body.RepairOrgan(static_cast<EOrgan>(Done.Arg)); break;
		case EAction::RemoveOrgan:
		{
			FOrganState Removed;
			const bool bRemoved = Body.RemoveOrgan(static_cast<EOrgan>(Done.Arg), Removed);
			if (bRemoved && Done.Arg == static_cast<uint8>(EOrgan::Brain))
			{
				Me->GetPack()->ReceiveOrgan(ABrainView::Extract(*Done.Patient, Removed.Damage));
			}
			else if (bRemoved)
			{
				for (const auto& Item : Tables.Items)
				{
					if (Item.Value.Organs.Contains(static_cast<EOrgan>(Done.Arg)))
					{
						FOrganPart Part;
						Part.Item = Item.Key;
						Part.Damage = Removed.Damage;
						Me->GetPack()->ReceiveOrgan(Part);
						break;
					}
				}
			}
			break;
		}
		case EAction::ReplaceOrgan:
		{
			FOrganPart Part;
			if (Me->GetPack()->TakeOrgan(Done.Item, Part))
			{
				FOrganState New;
				New.Damage = Part.Damage;
				New.bDestroyed = Part.Damage >= Tables.Config.Organs[Done.Arg].DestroyedAt;
				Body.InstallOrgan(static_cast<EOrgan>(Done.Arg), New);
				if (Part.Mind)
				{
					Part.Mind->Enter(*Done.Patient);
				}
			}
			break;
		}
		case EAction::RemoveLimb:
		{
			FLimbState Removed;
			if (Body.RemoveLimb(Region, true, Removed))
			{
				Me->GetPack()->ReceiveOrgan(FOrganPart::FromLimb(Tables.LimbItem(Region), Removed));
			}
			break;
		}
		case EAction::AttachLimb:
		{
			FOrganPart Part;
			if (Me->GetPack()->TakeLimb(Done.Item, Part))
			{
				Body.AttachLimb(Region, Part.ToLimb());
			}
			break;
		}
		case EAction::RepairWound:
			if (Done.Arg >= Content::OldDamageArg)
			{
				Body.RepairOldDamage(static_cast<ERegion>(Done.Arg - Content::OldDamageArg));
			}
			else if (Body.RepairWound(Done.Arg))
			{
				// The wounds after it moved up by one: keep anyone working on those on the right one.
				for (TActorIterator<AFlatlineCharacter> It(GetWorld()); It; ++It)
				{
					FCareJob& Other = It->GetCare()->Job;
					const EAction Doing = static_cast<EAction>(Other.Action);
					const bool bOnWound = Doing == EAction::Pack || Doing == EAction::Dress || Doing == EAction::Suture || (Doing == EAction::RepairWound && Other.Arg < Content::OldDamageArg);
					if (*It != Me && Other.Patient == Done.Patient && bOnWound && Other.Arg > Done.Arg)
					{
						--Other.Arg;
					}
				}
			}
			break;
		case EAction::Close: Body.Close(Region); break;
		case EAction::Transfuse: Body.Transfuse(Tables.Items.FindChecked(Done.Item).BloodType, Tables.Config.BloodBagMl); break;
		case EAction::Check: Result = Body.IsCirculating() ? TEXT("Pulse and breathing") : TEXT("No pulse, not breathing"); break;
		default: break;
		}
		if (Exam.Patient == Done.Patient)
		{
			if (Action == EAction::Check || Action == EAction::Scan || Action == EAction::Cpr || Action == EAction::Defib)
			{
				Exam.Pulse = Body.IsCirculating() ? 1 : 2;
			}
			if (Action == EAction::Scan)
			{
				Exam.bScanned = true;
				Exam.BloodMl = FMath::RoundToInt(Body.GetBloodMl());
				Exam.BleedMlMin = FMath::RoundToInt(FMath::Min(Body.GetBleedMlMin(), 65535.0));
				Exam.Oxygen = FMath::RoundToInt(Body.GetOxygenDamage());
				Exam.Toxin = FMath::RoundToInt(Body.GetToxin());
				Exam.WindowSec = FMath::CeilToInt(Body.GetWindowRemainingSec());
				Exam.BloodType = Body.GetBloodType();
				for (int32 i = 0; i < NumOrgans; ++i)
				{
					SeeOrgan(Body, i);
				}
				Exam.Drugs.Reset();
				for (const auto& Entry : Body.GetDrugs())
				{
					FExamDrug& Seen = Exam.Drugs.AddDefaulted_GetRef();
					Seen.Drug = Entry.Key;
					Seen.Units = FMath::Clamp(FMath::CeilToInt(Entry.Value), 0, 255);
					Seen.Dose = static_cast<uint8>(Body.GetDose(Entry.Key));
				}
			}
		}
	});
	if (Spec.bConsumes && !Spec.bAnyOrgan && !Spec.bAnyLimb)
	{
		Me->GetPack()->Take(Done.Item);
	}
	UE_LOG(LogFlatline, Log, TEXT("CARE medic=%s patient=%s action=%s arg=%d result=%s"), *Me->GetName(), *Done.Patient->GetName(), *Spec.Name, Done.Arg, *Result);
	Stop(Result);
	NextExam = 0;
}

void UCareComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	if (Job.Seconds > 0)
	{
		const double Tolerance = Content::GetMedicalTables()->CareMoveToleranceCm;
		if (!IsValid(Job.Patient))
		{
			Stop(FString());
		}
		else if (FVector::Dist(GetOwner()->GetActorLocation(), JobFrom) > Tolerance || FVector::Dist(Job.Patient->GetActorLocation(), JobTo) > Tolerance)
		{
			Stop(TEXT("Interrupted by moving - nothing used"));
		}
		else
		{
			const FString Problem = WhyNot(Job.Patient, static_cast<EAction>(Job.Action), Job.Arg, Job.Item);
			if (!Problem.IsEmpty())
			{
				Stop(Problem);
			}
			else if (ServerNow() >= Job.StartedAt + Job.Seconds)
			{
				Apply();
			}
		}
	}
	if (Job.Seconds > 0 && IsValid(Job.Patient))
	{
		Job.Patient->GetMedical()->NoteTreated(IsCutting(Job.Action));
	}
	if (Exam.Patient && GetWorld()->GetTimeSeconds() >= NextExam)
	{
		NextExam = GetWorld()->GetTimeSeconds() + ExamInterval;
		SendExam();
	}
}

// ---- Examination ----

void UCareComponent::ServerExamine_Implementation(AFlatlineCharacter* Patient)
{
	Exam = FExamReport();
	Exam.Patient = CanReach(Patient) && GetCharacter()->GetMedical()->IsConscious() ? Patient : nullptr;
	NextExam = 0;
	if (!Exam.Patient && Patient)
	{
		ClientExam(Exam);
	}
}

void UCareComponent::SeeOrgan(const FPatient& Body, int32 i)
{
	const FOrganState& Organ = Body.GetOrgan(static_cast<EOrgan>(i));
	Exam.OrganDamage.SetNumZeroed(NumOrgans);
	Exam.OrganDamage[i] = FMath::CeilToInt(FMath::Min(100.0, 100 * Organ.Damage / Content::GetMedicalTables()->Config.Organs[i].DestroyedAt));
	Exam.OrgansMissing = Organ.bMissing ? Exam.OrgansMissing | 1 << i : Exam.OrgansMissing & ~(1 << i);
	Exam.OrgansLost = Organ.bDestroyed ? Exam.OrgansLost | 1 << i : Exam.OrgansLost & ~(1 << i);
}

void UCareComponent::SendExam()
{
	if (!CanReach(Exam.Patient) || !GetCharacter()->GetMedical()->IsConscious())
	{
		Exam = FExamReport();
		ClientExam(Exam);
		return;
	}
	const FPatient& Body = *Exam.Patient->GetMedical()->GetPatient();
	Exam.Wounds.Reset();
	for (const FWound& Wound : Body.GetWounds())
	{
		FExamWound& Seen = Exam.Wounds.AddDefaulted_GetRef();
		Seen.Region = static_cast<uint8>(Wound.Region);
		Seen.bBurn = Wound.Type == EDamageType::Burn;
		Seen.bArterial = Wound.bArterial;
		Seen.bDeep = Wound.bNeedsPacking;
		Seen.bPacked = Wound.bPacked;
		Seen.bDressed = Wound.bDressed;
	}
	Exam.Fractured = Exam.Splinted = Exam.Tourniquet = Exam.Disabled = Exam.Missing = Exam.OldDamage = 0;
	for (uint8 i = 0; i < NumRegions; ++i)
	{
		const ERegion Region = static_cast<ERegion>(i);
		Exam.Fractured |= Body.IsFractured(Region) ? 1 << i : 0;
		Exam.Splinted |= Body.IsSplinted(Region) ? 1 << i : 0;
		Exam.Tourniquet |= Body.HasTourniquet(Region) ? 1 << i : 0;
		Exam.Missing |= Body.IsMissing(Region) ? 1 << i : 0;
		Exam.OldDamage |= Body.GetOldDamage(Region) >= 0.5 ? 1 << i : 0;
		Exam.Disabled |= IsLimb(i) && Body.GetLimbLoad(Region) >= 1 ? 1 << i : 0;
	}
	Exam.bResponsive = Body.IsConscious();
	Exam.Opened = 0;
	for (int32 i = 0; i < NumRegions; ++i)
	{
		Exam.Opened |= Body.IsOpen(static_cast<ERegion>(i)) ? 1 << i : 0;
	}
	for (int32 i = 0; i < NumOrgans; ++i)
	{
		if (Exam.Opened & (1 << static_cast<int32>(FPatient::RegionOf(static_cast<EOrgan>(i)))))
		{
			SeeOrgan(Body, i);
		}
	}
	Exam.bOnTable = Exam.Patient->GetHaul()->GetTable() != nullptr;
	Exam.FlinchPercent = Exam.bOnTable ? FMath::CeilToInt(100 * Body.GetFlinchChance()) : 0;
	ClientExam(Exam);
}

void UCareComponent::ClientExam_Implementation(const FExamReport& NewExam)
{
	Exam = NewExam;
}

void UCareComponent::ClientNote_Implementation(const FString& NewNote)
{
	Note = NewNote;
}
