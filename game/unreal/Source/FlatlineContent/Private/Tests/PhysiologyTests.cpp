// Behaviour ported from the Godot suites (test_physiology, test_organs, test_recovery), run against the canonical tables.
// Where the 2026-12-24 rulings changed the rules, the test asserts the ruling and says so.

#include "Misc/AutomationTest.h"
#include "MedicalTables.h"
#include "Patient.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace Flatline::Tests
{
	using namespace Medical;

	struct FFixture
	{
		TSharedRef<FMedicalConfig> Config = MakeShared<FMedicalConfig>();
		TMap<FName, FImpactProfile> Profiles;
		bool bLoaded = false;

		explicit FFixture(FAutomationTestBase& Test)
		{
			Content::FMedicalTables Tables;
			TArray<FString> Errors;
			bLoaded = Content::LoadMedicalTables(Content::GetMedicalDataDir(), Tables, Errors);
			for (const FString& Error : Errors)
			{
				Test.AddError(Error);
			}
			*Config = Tables.Config;
			Profiles = Tables.ImpactProfiles;
		}

		FPatient Patient(const TCHAR* BloodType = TEXT("A+")) const { return FPatient(Config, FName(BloodType)); }
	};

	FHit Hit(ERegion Region, double Damage, TOptional<EOrgan> Organ = {}, TOptional<FImpactProfile> Profile = {})
	{
		return { Region, Damage, EDamageType::Brute, Organ, Profile };
	}
}

using namespace Flatline;
using namespace Flatline::Medical;
using namespace Flatline::Tests;

#define FLATLINE_TEST(ClassName, Path) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(ClassName, "Flatline.Medical." Path, EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter) \
	bool ClassName::RunTest(const FString& Parameters)

FLATLINE_TEST(FFlatlineTablesTest, "Tables")
{
	const FFixture F(*this);
	TestTrue(TEXT("canonical tables load"), F.bLoaded);
	TestEqual(TEXT("blood volume comes from the table"), F.Config->BloodVolumeMl, 5000.0);
	TestEqual(TEXT("four impact profiles"), F.Profiles.Num(), 4);

	Content::FMedicalTables Tables;
	TArray<FString> Errors;
	TestFalse(TEXT("missing tables fail the load"), Content::LoadMedicalTables(TEXT("Z:/does/not/exist"), Tables, Errors));
	TestTrue(TEXT("and say why"), Errors.Num() > 0);
	return true;
}

FLATLINE_TEST(FFlatlineBleedingTest, "Bleeding")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient P = F.Patient();
	P.TakeHit(Hit(ERegion::LegR, 30));
	TestEqual(TEXT("no instant blood loss"), P.GetBloodMl(), 5000.0);
	TestEqual(TEXT("flow follows damage"), P.GetBleedMlMin(), 75.0);
	P.Tick(60);
	TestEqual(TEXT("one minute drains one minute of flow"), P.GetBloodMl(), 4925.0, 0.01);
	TestEqual(TEXT("bleeding never adds body damage"), P.GetRegionDamage(ERegion::LegR), 30.0);

	FPatient Big = F.Patient();
	Big.TakeHit(Hit(ERegion::LegL, 600));
	TestTrue(TEXT("body damage total never kills"), Big.IsConscious());
	Big.SetBloodMl(1000);
	Big.Tick(1);
	TestTrue(TEXT("low blood drives OXY before arrest"), Big.IsCirculating() && Big.GetOxygenDamage() > 0);
	Big.Tick(180);
	TestTrue(TEXT("blood loss eventually arrests"), Big.GetVitalState() == EVitalState::Arrest);

	FPatient Sixty = F.Patient();
	Sixty.SetBloodMl(2000);
	Sixty.Tick(1);
	TestTrue(TEXT("60 percent loss blacks out with circulation"), Sixty.GetCondition() == ECondition::Unconscious);

	FPatient Supported = F.Patient();
	Supported.SetBloodMl(2000);
	Supported.ExternalOxyPerSec = 12;
	Supported.Tick(1);
	TestEqual(TEXT("enough external support counters the deficit"), Supported.GetOxygenDamage(), 0.0);
	return true;
}

FLATLINE_TEST(FFlatlineWoundCareTest, "WoundCare")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient P = F.Patient();
	P.TakeHit(Hit(ERegion::ArmL, 20));
	P.TakeHit(Hit(ERegion::ArmL, 30));
	P.TakeHit(Hit(ERegion::Chest, 10));
	TestTrue(TEXT("dresses a wound on the arm"), P.DressWorst(ERegion::ArmL));
	TestEqual(TEXT("one dressing stops only the worst arm wound"), P.GetBleedMlMin(), 75.0);
	P.SetTourniquet(ERegion::ArmL, true);
	TestEqual(TEXT("tourniquet stops the whole limb only"), P.GetBleedMlMin(), 25.0);
	P.Tick(F.Config->TourniquetDelaySec);
	TestEqual(TEXT("no tourniquet harm inside the grace period"), P.GetLimbLoad(ERegion::ArmL), 0.5);
	P.Tick(2);
	TestTrue(TEXT("harm after the grace period, tracked separately"),
		P.GetLimbLoad(ERegion::ArmL) > 0.5 && FMath::IsNearlyEqual(P.GetTourniquetDamage(ERegion::ArmL), 1.2, 0.001));
	P.SetTourniquet(ERegion::ArmL, false);
	TestEqual(TEXT("removal exposes the undressed wound"), P.GetBleedMlMin(), 75.0);
	P.SetTourniquet(ERegion::Chest, true);
	TestEqual(TEXT("no tourniquet on the chest"), P.GetBleedMlMin(), 75.0);

	FPatient Deep = F.Patient();
	Deep.TakeHit(Hit(ERegion::Chest, 40));
	TestFalse(TEXT("dressing does not hold on an unpacked deep wound"), Deep.DressWound(0));
	TestTrue(TEXT("packing works once"), Deep.PackWound(0) && !Deep.PackWound(0));
	TestEqual(TEXT("packing leaves a quarter of the flow"), Deep.GetBleedMlMin(), 25.0);
	TestTrue(TEXT("dressing holds after packing"), Deep.DressWound(0));
	TestEqual(TEXT("bleeding stopped"), Deep.GetBleedMlMin(), 0.0);
	TestFalse(TEXT("invalid wound index is refused"), Deep.DressWound(7) || Deep.PackWound(-1));

	FPatient Arrested = F.Patient();
	Arrested.TakeHit(Hit(ERegion::LegL, 20));
	Arrested.Arrest();
	TestEqual(TEXT("arrest suppresses flow"), Arrested.GetBleedMlMin(), 7.5, 0.001);
	Arrested.Revive();
	TestEqual(TEXT("revival restores untreated flow"), Arrested.GetBleedMlMin(), 50.0);
	return true;
}

FLATLINE_TEST(FFlatlineOxygenTest, "OxygenAndStamina")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	struct FBand { double Oxy; ECondition Expected; };
	const FBand Bands[] = {
		{ 99, ECondition::Healthy }, { 100, ECondition::Impaired }, { 150, ECondition::Delirious },
		{ 250, ECondition::Unconscious }, { 400, ECondition::Arrest },
	};
	for (const FBand& Band : Bands)
	{
		FPatient P = F.Patient();
		P.AddOxygenDamage(Band.Oxy);
		TestTrue(FString::Printf(TEXT("OXY %.0f lands on the right rung"), Band.Oxy), P.GetCondition() == Band.Expected);
		TestEqual(FString::Printf(TEXT("OXY %.0f consciousness"), Band.Oxy), P.IsConscious(), Band.Oxy < 250);
	}

	FPatient Damaged = F.Patient();
	Damaged.DamageOrgan(EOrgan::LungL, 45);
	Damaged.Tick(10);
	TestEqual(TEXT("one damaged lung leaves half a brain of surplus"), Damaged.GetOxygenBalance(), F.Config->BrainOxyPerSec * 0.5);

	FPatient OneLung = F.Patient();
	OneLung.DamageOrgan(EOrgan::LungL, 90);
	OneLung.Tick(10);
	TestEqual(TEXT("one healthy lung exactly balances"), OneLung.GetOxygenBalance(), 0.0);
	TestEqual(TEXT("without building OXY"), OneLung.GetOxygenDamage(), 0.0);

	FPatient NoLungs = F.Patient();
	NoLungs.DamageOrgan(EOrgan::LungL, 90);
	NoLungs.DamageOrgan(EOrgan::LungR, 90);
	NoLungs.Tick(32);
	TestTrue(TEXT("no lungs: unconscious but circulating at 32 s"), NoLungs.GetCondition() == ECondition::Unconscious);
	NoLungs.Tick(28);
	TestTrue(TEXT("no lungs: arrest within a minute"), NoLungs.GetVitalState() == EVitalState::Arrest);

	FPatient Runner = F.Patient();
	Runner.bSprinting = true;
	Runner.Tick(10);
	TestTrue(TEXT("sprinting to empty exhausts"), Runner.GetStamina() == 0 && Runner.IsExhausted());
	Runner.bSprinting = false;
	Runner.Tick(1);
	TestTrue(TEXT("surplus refills stamina"), Runner.GetStamina() > 0);
	const double Reserve = Runner.GetStamina();
	Runner.DamageOrgan(EOrgan::LungL, 100);
	Runner.DamageOrgan(EOrgan::LungR, 100);
	Runner.Tick(1);
	TestEqual(TEXT("no refill on a deficit"), Runner.GetStamina(), Reserve);
	return true;
}

FLATLINE_TEST(FFlatlineRevivalTest, "ArrestAndRevival")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient P = F.Patient();
	P.AddOxygenDamage(400);
	TestEqual(TEXT("arrest starts a full window"), P.GetWindowRemainingSec(), 900.0);
	P.Tick(30);
	TestEqual(TEXT("window runs in real time"), P.GetWindowRemainingSec(), 870.0);
	P.bUnderActiveTreatment = true;
	P.Tick(40);
	TestEqual(TEXT("active treatment slows it to a quarter"), P.GetWindowRemainingSec(), 860.0);
	TestTrue(TEXT("defib works"), P.Revive());
	TestEqual(TEXT("defib leaves OXY at 200"), P.GetOxygenDamage(), 200.0);
	TestEqual(TEXT("each shock damages the heart"), P.GetOrgan(EOrgan::Heart).Damage, F.Config->DefibHeartDamage);
	P.Tick(0.1);
	TestTrue(TEXT("a healthy body recovers after the shock"), P.IsConscious() && P.GetOxygenDamage() < 200);
	TestFalse(TEXT("no defib on a beating heart"), P.Revive());
	P.Arrest();
	TestEqual(TEXT("the next arrest gets a full window"), P.GetWindowRemainingSec(), 900.0);

	// Ruling 2026-12-24: expiry makes the body unviable, not the player dead.
	P.bUnderActiveTreatment = false;
	P.Tick(900);
	TestTrue(TEXT("window expiry makes the body unviable"), P.GetCondition() == ECondition::UnviableBody);
	TestFalse(TEXT("the brain is still intact for recovery"), P.GetOrgan(EOrgan::Brain).bDestroyed);
	TestFalse(TEXT("an unviable body cannot be defibbed"), P.Revive());
	return true;
}

FLATLINE_TEST(FFlatlineOrgansTest, "Organs")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient Heart = F.Patient();
	Heart.TakeHit(Hit(ERegion::Chest, 45, EOrgan::Heart));
	TestTrue(TEXT("45 damage impairs the heart"), Heart.IsOrganImpaired(EOrgan::Heart));
	Heart.Tick(8);
	TestTrue(TEXT("a damaged heart brings delirium within seconds"), Heart.GetCondition() == ECondition::Delirious);

	FPatient NoHeart = F.Patient();
	NoHeart.DamageOrgan(EOrgan::Heart, 90);
	TestTrue(TEXT("heart destruction arrests at once"), NoHeart.GetVitalState() == EVitalState::Arrest);
	TestTrue(TEXT("revival is not gated by the heart"), NoHeart.Revive() && NoHeart.IsConscious());
	NoHeart.Tick(10);
	TestTrue(TEXT("but it re-arrests within seconds"), NoHeart.GetVitalState() == EVitalState::Arrest);

	// Ruling 2026-12-24: brain destruction is a vital failure with a window, not true death.
	FPatient NoBrain = F.Patient();
	NoBrain.TakeHit(Hit(ERegion::Head, 85, EOrgan::Brain));
	TestTrue(TEXT("brain destruction arrests"), NoBrain.GetVitalState() == EVitalState::Arrest);
	TestEqual(TEXT("with a full window"), NoBrain.GetWindowRemainingSec(), 900.0);
	TestFalse(TEXT("defib cannot restart a destroyed brain"), NoBrain.Revive());
	NoBrain.SetOrgan(EOrgan::Brain, FOrganState());
	TestTrue(TEXT("after brain repair it can"), NoBrain.Revive());

	FPatient Graze = F.Patient();
	Graze.TakeHit(Hit(ERegion::Head, 85));
	TestTrue(TEXT("a head wound that misses the brain does not down"), Graze.IsConscious() && Graze.GetOrgan(EOrgan::Brain).Damage == 0);
	return true;
}

FLATLINE_TEST(FFlatlineStagedHitsTest, "StagedOrganHits")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	for (const TPair<FName, FImpactProfile>& Entry : F.Profiles)
	{
		for (const bool bCritical : { false, true })
		{
			FImpactProfile Profile = Entry.Value;
			Profile.bCritical = bCritical;
			for (const EOrgan Organ : { EOrgan::Brain, EOrgan::LungL, EOrgan::LungR, EOrgan::Liver, EOrgan::Heart })
			{
				const int32 Needed = Organ == EOrgan::Liver ? 4 : (Organ == EOrgan::Brain && bCritical ? 1 : 2);
				FPatient P = F.Patient();
				for (int32 n = 1; n <= Needed; ++n)
				{
					P.TakeHit(Hit(ERegion::Chest, Profile.Brute, Organ, Profile));
					TestEqual(FString::Printf(TEXT("%s critical=%d organ=%d hit %d of %d"), *Entry.Key.ToString(), bCritical, static_cast<int32>(Organ), n, Needed),
						P.GetOrgan(Organ).bDestroyed, n == Needed);
					if (n == 1 && Organ == EOrgan::Brain && !bCritical)
					{
						TestEqual(TEXT("a damaged brain doubles demand"), P.GetOxygenBalance(), 0.0);
					}
					if (n == 1 && Organ == EOrgan::Heart)
					{
						TestEqual(TEXT("only a critical heart hit arrests at once"), P.GetVitalState() == EVitalState::Arrest, bCritical);
					}
				}
			}
		}
	}
	return true;
}

FLATLINE_TEST(FFlatlineToxinTest, "ToxinAndTransfusion")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient Toxic = F.Patient();
	Toxic.AddToxin(500);
	TestTrue(TEXT("toxin never kills by total"), Toxic.IsConscious() && Toxic.GetToxin() == 400);
	Toxic.Tick(20);
	TestTrue(TEXT("toxin damages organs at different rates"),
		Toxic.GetOrgan(EOrgan::Liver).Damage > Toxic.GetOrgan(EOrgan::Heart).Damage && Toxic.GetOrgan(EOrgan::Heart).Damage > 0);

	FPatient Healthy = F.Patient();
	Healthy.AddToxin(20);
	Healthy.Tick(60);
	TestEqual(TEXT("a healthy liver filters"), Healthy.GetToxin(), 17.0, 0.01);

	FPatient Impaired = F.Patient();
	Impaired.DamageOrgan(EOrgan::Liver, 50);
	Impaired.AddToxin(20);
	Impaired.Tick(60);
	TestEqual(TEXT("a damaged liver stops filtering"), Impaired.GetToxin(), 20.0, 0.01);

	FPatient Failed = F.Patient();
	Failed.DamageOrgan(EOrgan::Liver, 90);
	Failed.Tick(60);
	TestEqual(TEXT("a destroyed liver makes toxin"), Failed.GetToxin(), 10.0, 0.01);
	Failed.SetOrgan(EOrgan::Liver, FOrganState());
	Failed.Tick(60);
	TestEqual(TEXT("a transplant is a state swap"), Failed.GetToxin(), 7.0, 0.01);

	FPatient Match = F.Patient();
	Match.SetBloodMl(3000);
	Match.Transfuse(FName(TEXT("A-")), 600);
	TestTrue(TEXT("compatible blood restores volume without toxin"), Match.GetBloodMl() == 3600 && Match.GetToxin() == 0);

	FPatient Mismatch = F.Patient();
	Mismatch.Transfuse(FName(TEXT("B+")), 500);
	TestEqual(TEXT("incompatible blood is toxic"), Mismatch.GetToxin(), 40.0);
	return true;
}

FLATLINE_TEST(FFlatlineLimbsTest, "Limbs")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient P = F.Patient();
	P.TakeHit(Hit(ERegion::LegL, 100));
	TestFalse(TEXT("one lost leg is not crawl-only"), P.IsCrawlOnly());
	P.TakeHit(Hit(ERegion::LegR, 100));
	TestTrue(TEXT("two lost legs are crawl-only, still conscious"), P.IsCrawlOnly() && P.IsConscious());
	P.TakeHit(Hit(ERegion::ArmL, 100));
	TestEqual(TEXT("one functional arm left"), P.GetFunctionalArms(), 1);
	return true;
}

FLATLINE_TEST(FFlatlinePainTest, "Pain")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	const FMedicalConfig& C = *F.Config;
	TestEqual(TEXT("seven tiers"), C.PainTiers.Num(), 7);
	TestTrue(TEXT("tier boundaries"), C.PainTierFor(19.9).Name == TEXT("none") && C.PainTierFor(20).Name == TEXT("mild") && C.PainTierFor(100).bCollapse);

	FPatient P = F.Patient();
	P.TakeHit(Hit(ERegion::Chest, 30));
	P.Tick(2);
	TestEqual(TEXT("pain follows damage"), P.GetPain(), 30 * C.PainPerBrute, 0.01);
	P.DressWound(0);
	P.Tick(30);
	TestEqual(TEXT("dressing the wound eases it a little"), P.GetPain(), 30 * C.PainPerBrute * FMath::Lerp(C.PainDressedFactor, C.PainSettledFactor, 30 / C.PainSettleSec), 0.05);
	P.Tick(C.PainSettleSec);
	const double Floor = 30 * C.PainPerBrute * C.PainSettledFactor;
	TestEqual(TEXT("it fades"), P.GetPain(), Floor, 0.01);
	P.Tick(3600);
	TestEqual(TEXT("but only down to a point"), P.GetPain(), Floor, 0.01);
	TestTrue(TEXT("surgery removes the wound and its damage"), P.RepairWound(0) && P.GetWounds().IsEmpty() && P.GetRegionDamage(ERegion::Chest) == 0);
	P.Tick(30);
	TestEqual(TEXT("and its pain"), P.GetPain(), 0.0);

	FPatient Many = F.Patient();
	Many.TakeHit(Hit(ERegion::Chest, 20));
	Many.TakeHit(Hit(ERegion::ArmL, 10));
	Many.TakeHit(Hit(ERegion::LegR, 10));
	TestFalse(TEXT("an open wound cannot be repaired yet"), Many.RepairWound(0));
	Many.Tick(3);
	TestEqual(TEXT("the worst wound counts in full, the others in part"), Many.GetPain(), (20 + C.PainOtherShare * 20) * C.PainPerBrute, 0.01);
	FPatient Refitted = F.Patient();
	FLimbState Bad;
	Refitted.RemoveLimb(ERegion::ArmL, true, Bad);
	Bad.Brute = 50;
	Refitted.AttachLimb(ERegion::ArmL, Bad);
	TestTrue(TEXT("a damaged limb put back on can be repaired"), Refitted.GetOldDamage(ERegion::ArmL) == 50 && Refitted.RepairOldDamage(ERegion::ArmL) && Refitted.GetRegionDamage(ERegion::ArmL) == 0 && !Refitted.RepairOldDamage(ERegion::ArmL));

	// Ruling: pain never knocks anyone out and never feeds OXY.
	FPatient Agony = F.Patient();
	Agony.TakeHit(Hit(ERegion::LegL, 300));
	Agony.SetTourniquet(ERegion::LegL, true);
	Agony.Tick(30);
	TestTrue(TEXT("maximum pain collapses"), Agony.GetPain() == 100 && C.PainTierFor(Agony.GetPain()).bCollapse);
	TestTrue(TEXT("but the patient stays awake with no OXY damage"), Agony.IsConscious() && Agony.GetOxygenDamage() == 0);

	FPatient Oxy = F.Patient();
	Oxy.AddOxygenDamage(200);
	Oxy.Tick(1);
	TestEqual(TEXT("OXY damage does not hurt"), Oxy.GetPain(), 0.0);
	return true;
}

FLATLINE_TEST(FFlatlineFractureTest, "Fractures")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	auto BoneHit = [](double Damage) { FHit Shot = Hit(ERegion::LegL, Damage); Shot.bBone = true; return Shot; };
	FPatient Flesh = F.Patient();
	Flesh.TakeHit(Hit(ERegion::LegL, 90));
	TestFalse(TEXT("flesh hits never break a bone"), Flesh.IsFractured(ERegion::LegL));

	FPatient P = F.Patient();
	P.TakeHit(BoneHit(16));
	TestFalse(TEXT("one rifle hit does not break a leg"), P.IsFractured(ERegion::LegL));
	TestFalse(TEXT("nothing to splint yet"), P.Splint(ERegion::LegL));
	P.TakeHit(BoneHit(16));
	TestTrue(TEXT("two do"), P.IsFractured(ERegion::LegL));
	P.DressWorst();
	P.DressWorst();
	P.Tick(60);
	const double Broken = P.GetPain();
	const double Before = P.GetRegionDamage(ERegion::LegL);
	P.Tick(10);
	TestEqual(TEXT("a broken leg at rest gets no worse"), P.GetRegionDamage(ERegion::LegL), Before);
	P.bMoving = true;
	P.Tick(10);
	TestEqual(TEXT("walking on it does damage"), P.GetRegionDamage(ERegion::LegL), Before + 10 * F.Config->FractureWalkDamagePerSec, 0.01);
	TestTrue(TEXT("splinting works once"), P.Splint(ERegion::LegL) && !P.Splint(ERegion::LegL));
	const double Splinted = P.GetRegionDamage(ERegion::LegL);
	P.Tick(30);
	TestEqual(TEXT("a splint stops walking damage"), P.GetRegionDamage(ERegion::LegL), Splinted);
	TestTrue(TEXT("and eases the pain"), P.GetPain() < Broken);
	TestTrue(TEXT("but the bone is still broken"), P.IsFractured(ERegion::LegL));
	TestTrue(TEXT("setting mends it"), P.SetFracture(ERegion::LegL) && !P.IsFractured(ERegion::LegL));
	TestEqual(TEXT("without healing the limb"), P.GetRegionDamage(ERegion::LegL), Splinted);
	P.TakeHit(BoneHit(5));
	TestFalse(TEXT("a mended bone does not snap at the next scratch"), P.IsFractured(ERegion::LegL));

	FPatient Torso = F.Patient();
	Torso.TakeHit(Hit(ERegion::Chest, 90));
	TestFalse(TEXT("only limbs break"), Torso.IsFractured(ERegion::Chest));

	FPatient Arrested = F.Patient();
	TestFalse(TEXT("no CPR on a beating heart"), Arrested.Cpr());
	Arrested.Arrest();
	TestTrue(TEXT("CPR extends the window once per arrest"), Arrested.Cpr() && !Arrested.Cpr());
	TestEqual(TEXT("by the table value"), Arrested.GetWindowRemainingSec(), 900.0 + F.Config->CprExtensionSec);
	Arrested.Revive();
	Arrested.Arrest();
	TestTrue(TEXT("and again on the next arrest"), Arrested.Cpr());
	return true;
}

FLATLINE_TEST(FFlatlineArteryTest, "Arteries")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	const FImpactProfile Round = F.Profiles.FindChecked(FName(TEXT("A.plain"))); // not a deep-wound round
	FHit Shot = Hit(ERegion::LegR, Round.Brute, {}, Round);
	Shot.bArtery = true;

	FPatient P = F.Patient();
	P.TakeHit(Shot);
	const double Flow = Round.FlowMlMin + F.Config->ArteryFlowMlMin;
	TestEqual(TEXT("an artery adds its flow"), P.GetBleedMlMin(), Flow);
	TestFalse(TEXT("a dressing will not hold it"), P.DressWound(0));
	FPatient Untreated = P;
	Untreated.Tick(60);
	TestTrue(TEXT("a minute is survivable"), Untreated.IsConscious());
	Untreated.Tick(150);
	TestFalse(TEXT("three and a half are not"), Untreated.IsConscious());
	P.SetTourniquet(ERegion::LegR, true);
	TestEqual(TEXT("a tourniquet stops it"), P.GetBleedMlMin(), 0.0);
	P.SetTourniquet(ERegion::LegR, false);
	TestTrue(TEXT("packing slows it"), P.PackWound(0) && P.GetBleedMlMin() < Flow * 0.5);
	TestFalse(TEXT("but a dressing still does not hold"), P.DressWound(0) || P.DressWorst());
	TestTrue(TEXT("suturing closes it, once"), P.SutureWound(0) && !P.SutureWound(0) && P.GetBleedMlMin() == 0);
	FPatient Unpacked = Untreated;
	TestTrue(TEXT("packing first is optional"), Unpacked.SutureWound(0) && Unpacked.GetBleedMlMin() == 0);
	FPatient Plain = F.Patient();
	Plain.TakeHit(Hit(ERegion::LegR, 20));
	TestFalse(TEXT("ordinary wounds are not sutured"), Plain.SutureWound(0));
	return true;
}

FLATLINE_TEST(FFlatlineDrugTest, "Medicines")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	const FName Mild(TEXT("painstop")), Strong(TEXT("oxikodon")), Sleep(TEXT("somnalin")), Antitoxin(TEXT("dyloven"));
	const FDrugRules& Rules = F.Config->Drugs.FindChecked(Strong);

	FPatient P = F.Patient();
	P.TakeHit(Hit(ERegion::Chest, 60));
	P.Tick(2);
	const double Raw = P.GetPain();
	const double Bleeding = P.GetBleedMlMin();
	P.GiveDrug(Mild, 15);
	P.GiveDrug(Strong, 10);
	P.Tick(30);
	TestEqual(TEXT("only the strongest painkiller counts"), P.GetPain(), FMath::Max(0.0, Raw - Rules.PainRelief), 0.01);
	TestEqual(TEXT("it hides pain and heals nothing"), P.GetBleedMlMin(), Bleeding);
	P.Tick(60 * 20);
	FPatient Late = F.Patient();
	Late.TakeHit(Hit(ERegion::Chest, 60));
	Late.DressWound(0);
	Late.GiveDrug(Strong, 10);
	Late.Tick(60 * 10 / Rules.WearsOffPerMin + 30);
	TestTrue(TEXT("it wears off and the pain returns"), Late.GetDrugs().IsEmpty() && Late.GetPain() > 0);

	FPatient Od = F.Patient();
	Od.GiveDrug(Strong, Rules.OverdoseAt);
	TestTrue(TEXT("at the limit is safe"), Od.GetDose(Strong) == EDose::Safe);
	Od.GiveDrug(Strong, 5);
	TestTrue(TEXT("above it is an overdose"), Od.GetDose(Strong) == EDose::Overdose);
	TestEqual(TEXT("which doubles the relief"), Od.GetPainRelief(), 2 * Rules.PainRelief);
	Od.Tick(30);
	TestTrue(TEXT("and poisons"), Od.GetToxin() > 5);
	FPatient Cured = Od;
	Cured.GiveDrug(Antitoxin, 10);
	Cured.Tick(60);
	Od.Tick(60);
	TestTrue(TEXT("antitoxin clears it faster"), Cured.GetToxin() < Od.GetToxin());

	TestTrue(TEXT("and purges other medicines"), Cured.GetDrugs().FindRef(Strong) < Od.GetDrugs().FindRef(Strong) - 10);
	TestTrue(TEXT("but not itself faster"), FMath::IsNearlyEqual(Cured.GetDrugs().FindRef(Antitoxin), 10 - F.Config->Drugs[Antitoxin].WearsOffPerMin, 0.2));

	const FName Oxygen(TEXT("dexalin"));
	FPatient NoLungs = F.Patient();
	NoLungs.DamageOrgan(EOrgan::LungL, 100);
	NoLungs.DamageOrgan(EOrgan::LungR, 100);
	NoLungs.AddOxygenDamage(200);
	FPatient Helped = NoLungs;
	Helped.GiveDrug(Oxygen, 10);
	Helped.Tick(20);
	NoLungs.Tick(20);
	TestTrue(TEXT("oxygen medicine heals OXY even without lungs"), Helped.GetOxygenDamage() < 200 && NoLungs.GetOxygenDamage() > 300);
	const double Low = Helped.GetOxygenDamage();
	Helped.Tick(60);
	TestTrue(TEXT("only for a while"), Helped.GetDrugs().IsEmpty() && Helped.GetOxygenDamage() > Low);

	FPatient Critical = F.Patient();
	Critical.GiveDrug(Strong, 60);
	Critical.Tick(150);
	TestTrue(TEXT("a critical overdose stops the breathing and then the heart"), Critical.GetVitalState() == EVitalState::Arrest);
	const double Held = Critical.GetDrugs()[Strong];
	Critical.Tick(30);
	TestEqual(TEXT("drugs do not wear off without a pulse"), Critical.GetDrugs()[Strong], Held);

	FPatient Under = F.Patient();
	Under.GiveDrug(Sleep, 10);
	Under.Tick(5);
	TestTrue(TEXT("anaesthetic puts the patient under with a pulse and no OXY damage"), !Under.IsConscious() && Under.IsCirculating() && Under.GetOxygenDamage() == 0);
	Under.Tick(180);
	TestTrue(TEXT("and they wake by themselves"), Under.IsConscious());
	return true;
}

FLATLINE_TEST(FFlatlineSurgeryTest, "Surgery")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	FPatient P = F.Patient();
	P.DamageOrgan(EOrgan::LungL, 100);
	TestFalse(TEXT("no repair through closed skin"), P.RepairOrgan(EOrgan::LungL));
	TestFalse(TEXT("limbs are not opened"), P.Open(ERegion::LegL));
	TestTrue(TEXT("open once"), P.Open(ERegion::Chest) && !P.Open(ERegion::Chest));
	TestTrue(TEXT("an open chest bleeds"), P.GetBleedMlMin() > 0);
	TestFalse(TEXT("the brain is not in the chest"), P.RepairOrgan(EOrgan::Brain));
	TestFalse(TEXT("a healthy organ needs nothing"), P.RepairOrgan(EOrgan::Heart));
	TestTrue(TEXT("a destroyed lung is repaired"), P.RepairOrgan(EOrgan::LungL) && !P.GetOrgan(EOrgan::LungL).bDestroyed);
	TestTrue(TEXT("closing stops the bleeding"), P.Close(ERegion::Chest) && P.GetBleedMlMin() == 0);

	FPatient Brain = F.Patient();
	Brain.DamageOrgan(EOrgan::Brain, 100);
	TestFalse(TEXT("no defib on a destroyed brain"), Brain.Revive());
	Brain.Open(ERegion::Head);
	TestTrue(TEXT("repair it, then the defib works"), Brain.RepairOrgan(EOrgan::Brain) && Brain.Revive());

	FPatient Awake = F.Patient();
	TestEqual(TEXT("no relief: full risk"), Awake.GetFlinchChance(), F.Config->SurgeryFlinchChance);
	Awake.bUnderKnife = true;
	Awake.Tick(3);
	TestTrue(TEXT("and it hurts badly"), Awake.GetPain() >= 60);
	Awake.GiveDrug(TEXT("toradol"), 10);
	TestTrue(TEXT("a medium painkiller lowers the risk"), Awake.GetFlinchChance() > 0 && Awake.GetFlinchChance() < F.Config->SurgeryFlinchChance);
	Awake.GiveDrug(TEXT("oxikodon"), 10);
	Awake.Tick(30);
	TestTrue(TEXT("a strong one makes it painless while awake"), Awake.IsConscious() && Awake.GetFlinchChance() == 0 && Awake.GetPain() == 0);
	FPatient Under = F.Patient();
	Under.GiveDrug(TEXT("somnalin"), 10);
	TestEqual(TEXT("so does being under"), Under.GetFlinchChance(), 0.0);
	return true;
}

FLATLINE_TEST(FFlatlineTransplantTest, "Transplants")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	FPatient Donor = F.Patient(), P = F.Patient();
	FOrganState Part;
	TestFalse(TEXT("nothing comes out through closed skin"), Donor.RemoveOrgan(EOrgan::LungL, Part));
	Donor.Open(ERegion::Chest);
	Donor.DamageOrgan(EOrgan::LungL, 20);
	TestTrue(TEXT("a lung comes out as it was"), Donor.RemoveOrgan(EOrgan::LungL, Part) && Part.Damage == 20 && !Part.bMissing && !Part.bDestroyed);
	TestFalse(TEXT("only once"), Donor.RemoveOrgan(EOrgan::LungL, Part));
	TestFalse(TEXT("an empty slot cannot be repaired"), Donor.RepairOrgan(EOrgan::LungL));
	TestTrue(TEXT("losing one lung is survivable"), Donor.IsCirculating());

	P.Open(ERegion::Chest);
	TestFalse(TEXT("the slot must be empty first"), P.InstallOrgan(EOrgan::LungL, Part));
	FOrganState Old;
	P.RemoveOrgan(EOrgan::LungL, Old);
	TestTrue(TEXT("donor lung goes in with its damage"), P.InstallOrgan(EOrgan::LungL, Part) && P.GetOrgan(EOrgan::LungL).Damage == 20);

	FOrganState Heart;
	TestTrue(TEXT("taking the heart stops the body"), P.RemoveOrgan(EOrgan::Heart, Heart) && P.GetVitalState() == EVitalState::Arrest);
	TestFalse(TEXT("nothing to shock"), P.Revive());
	TestTrue(TEXT("a new heart restarts"), P.InstallOrgan(EOrgan::Heart, FOrganState()) && P.Revive());
	return true;
}

FLATLINE_TEST(FFlatlineSeveredLimbTest, "SeveredLimbs")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;
	FPatient P = F.Patient();
	FHit Blast = Hit(ERegion::ArmL, F.Config->LimbSeversAt);
	TestFalse(TEXT("a bullet never severs"), P.WouldSever(Blast));
	Blast.bBlast = true;
	TestTrue(TEXT("a strong blast does"), P.WouldSever(Blast));
	Blast.Damage -= 1;
	TestFalse(TEXT("a weaker one does not"), P.WouldSever(Blast));
	Blast.Region = ERegion::Chest;
	Blast.Damage = 500;
	TestFalse(TEXT("only limbs come off"), P.WouldSever(Blast));

	P.TakeHit(Hit(ERegion::ArmL, 30));
	FLimbState Arm;
	TestTrue(TEXT("the arm keeps the damage it had"), P.RemoveLimb(ERegion::ArmL, false, Arm) && Arm.Brute == 30);
	TestFalse(TEXT("only once"), P.RemoveLimb(ERegion::ArmL, false, Arm));
	TestEqual(TEXT("one arm left"), P.GetFunctionalArms(), 1);
	TestEqual(TEXT("one wound: the stump"), P.GetWounds().Num(), 1);
	TestEqual(TEXT("it bleeds hard"), P.GetBleedMlMin(), F.Config->StumpFlowMlMin);
	TestFalse(TEXT("a dressing does not hold"), P.DressWound(0));
	P.SetTourniquet(ERegion::ArmL, true);
	TestEqual(TEXT("a tourniquet stops it"), P.GetBleedMlMin(), 0.0);
	const double Stump = P.GetRegionDamage(ERegion::ArmL);
	P.Tick(F.Config->TourniquetDelaySec + 120);
	TestEqual(TEXT("and does a stump no harm"), P.GetRegionDamage(ERegion::ArmL), Stump);
	P.SetTourniquet(ERegion::ArmL, false);
	TestTrue(TEXT("suturing closes it"), P.SutureWound(0) && P.GetBleedMlMin() == 0);
	TestTrue(TEXT("the arm goes back on with its old damage"), P.AttachLimb(ERegion::ArmL, Arm) && P.GetRegionDamage(ERegion::ArmL) == 30 && P.GetFunctionalArms() == 2 && P.GetWounds().IsEmpty());
	TestFalse(TEXT("no third arm"), P.AttachLimb(ERegion::ArmL, Arm));

	FLimbState Leg;
	FPatient Walker = F.Patient();
	TestTrue(TEXT("surgery leaves a closed stump"), Walker.RemoveLimb(ERegion::LegR, true, Leg) && Walker.GetBleedMlMin() == 0 && Walker.GetWounds().IsEmpty());
	TestTrue(TEXT("one missing leg means crawling"), Walker.IsCrawlOnly());
	Leg.bFractured = true;
	TestTrue(TEXT("a broken leg is still broken when attached"), Walker.AttachLimb(ERegion::LegR, Leg) && Walker.IsFractured(ERegion::LegR) && !Walker.IsCrawlOnly());
	return true;
}

FLATLINE_TEST(FFlatlineFrameRateTest, "FrameRateIndependence")
{
	const FFixture F(*this);
	if (!F.bLoaded) return false;

	FPatient Coarse = F.Patient();
	Coarse.TakeHit(Hit(ERegion::Chest, 30, EOrgan::LungL, F.Profiles.FindChecked(FName(TEXT("B.split")))));
	Coarse.AddToxin(50);
	FPatient Fine = Coarse;
	Coarse.Tick(120);
	for (int32 i = 0; i < 120 * 60; ++i)
	{
		Fine.Tick(1.0 / 60.0);
	}
	TestEqual(TEXT("same blood"), Fine.GetBloodMl(), Coarse.GetBloodMl(), 0.5);
	TestEqual(TEXT("same OXY"), Fine.GetOxygenDamage(), Coarse.GetOxygenDamage(), 0.5);
	TestEqual(TEXT("same toxin"), Fine.GetToxin(), Coarse.GetToxin(), 0.05);
	return true;
}

#undef FLATLINE_TEST

#endif
