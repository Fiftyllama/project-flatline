// Strict anatomical hits (medical-system-v1.md 2.5): an organ is hit only if the ray passes through its volume.

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MedicalTables.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Flatline;
using namespace Flatline::Medical;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineAnatomyTest, "Flatline.Combat.Anatomy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineAnatomyTest::RunTest(const FString& Parameters)
{
	const FAnatomy& Anatomy = Content::GetMedicalTables()->Anatomy;
	FBodyPose Stand;
	Stand.Feet = FVector(1000, 500, 20);
	Stand.Yaw = 180; // facing the shooter at the origin side
	Stand.Stature = Anatomy.Stature;

	// Straight shot at a point given in body space (y = the body's right).
	auto Shoot = [&](const FBodyPose& Pose, double Right, double Up)
	{
		const FVector Side = FRotator(0, Pose.Yaw, 0).RotateVector(FVector(0, Right, 0));
		const FVector At = Pose.Feet + Side + FVector(0, 0, Up);
		return TraceBody(Anatomy, Pose, At - FVector(900, 0, 0), At + FVector(900, 0, 0));
	};
	auto Is = [](const TOptional<FBodyHit>& Hit, ERegion Region, TOptional<EOrgan> Organ = {})
	{
		return Hit && Hit->Region == Region && Hit->Organ == Organ;
	};

	TestTrue(TEXT("centre of the head hits the brain"), Is(Shoot(Stand, 0, 170), ERegion::Head, EOrgan::Brain));
	TestTrue(TEXT("top edge of the head misses the brain"), Is(Shoot(Stand, 0, 186), ERegion::Head));
	TestTrue(TEXT("heart"), Is(Shoot(Stand, 0, 141), ERegion::Chest, EOrgan::Heart));
	TestTrue(TEXT("right lung is on the body's right"), Is(Shoot(Stand, 14, 130), ERegion::Chest, EOrgan::LungR));
	TestTrue(TEXT("left lung"), Is(Shoot(Stand, -14, 130), ERegion::Chest, EOrgan::LungL));
	TestTrue(TEXT("liver"), Is(Shoot(Stand, 12, 105), ERegion::Chest, EOrgan::Liver));
	TestTrue(TEXT("chest without an organ"), Is(Shoot(Stand, -20, 105), ERegion::Chest));
	TestTrue(TEXT("left arm"), Is(Shoot(Stand, -38, 130), ERegion::ArmL));
	TestTrue(TEXT("right leg"), Is(Shoot(Stand, 14, 44), ERegion::LegR));
	TestFalse(TEXT("between the legs misses"), Shoot(Stand, 0, 40).IsSet());
	TestFalse(TEXT("over the head misses"), Shoot(Stand, 0, 192).IsSet());

	// One bullet can pass through several structures, or slip between them.
	auto Inside = [&](double Right, double Up) { const TOptional<FBodyHit> Hit = Shoot(Stand, Right, Up); return Hit ? (Hit->bBone ? 1 : 0) + (Hit->bArtery ? 2 : 0) : -1; };
	TestEqual(TEXT("middle of the thigh: bone"), Inside(14, 60), 1);
	TestEqual(TEXT("inner thigh: artery"), Inside(9.5, 60), 2);
	TestEqual(TEXT("outer thigh: only flesh"), Inside(20, 60), 0);
	TestEqual(TEXT("shin: no artery"), Inside(9.5, 25), 0);
	TestEqual(TEXT("upper arm: bone"), Inside(-38, 140), 1);
	TestEqual(TEXT("inner upper arm: artery"), Inside(-34, 140), 2);
	TestEqual(TEXT("neck: arteries are only in arms and legs"), Inside(6, 160), 0);
	TestEqual(TEXT("chest: neither"), Inside(-20, 105), 0);

	const FVector ArmAt = Stand.Feet + FRotator(0, Stand.Yaw, 0).RotateVector(FVector(0, -38, 0)) + FVector(0, 0, 130);
	TestFalse(TEXT("nothing to hit where an arm is gone"), TraceBody(Anatomy, Stand, ArmAt - FVector(900, 0, 0), ArmAt + FVector(900, 0, 0), 1u << static_cast<int32>(ERegion::ArmL)).IsSet());

	FBodyPose Crouch = Stand;
	Crouch.Stature = 122;
	TestFalse(TEXT("a crouch clears a standing head shot"), Shoot(Crouch, 0, 170).IsSet());
	TestTrue(TEXT("the crouched head is lower"), Is(Shoot(Crouch, 0, 116), ERegion::Head, EOrgan::Brain));

	// Bent over a patient: the head is ahead of the hips and lower, and hit there and nowhere else.
	FBodyPose Bow = Crouch;
	Bow.Bow = 60;
	for (const FBodyVolume& Volume : Anatomy.Volumes)
	{
		FVector Size;
		const FVector Was = PlaceVolume(Anatomy, Volume, Crouch, Size).GetLocation(), Now = PlaceVolume(Anatomy, Volume, Bow, Size).GetLocation();
		if (Volume.Region == ERegion::Head)
		{
			TestTrue(TEXT("a bowed head is further forward and lower"), Now.X < Was.X - 35 && Now.Z < Was.Z - 15);
			const TOptional<FBodyHit> At = TraceBody(Anatomy, Bow, Now + FVector(0, 0, 200), Now);
			TestTrue(TEXT("a bowed head is hit where it is"), At && At->Region == ERegion::Head);
			TestFalse(TEXT("and not where it was"), TraceBody(Anatomy, Bow, Was + FVector(0, 200, 8), Was + FVector(0, -200, 8)).IsSet());
		}
		if (Volume.Region == ERegion::LegL)
		{
			TestTrue(TEXT("legs do not bow"), Was.Equals(Now));
		}
	}

	// With joints, an arm held forward is hit where it is held, and no longer where it would hang.
	FBodyPose Aiming = Stand;
	Aiming.Yaw = 0;
	Aiming.bJointed = true;
	Aiming.Hips = Aiming.Feet + FVector(0, 0, 92);
	for (int32 s = 0; s < 2; ++s)
	{
		const double Y = s ? 25 : -25;
		Aiming.Arms[s][0] = Aiming.Feet + FVector(0, Y, 151);
		Aiming.Arms[s][1] = Aiming.Feet + FVector(18, Y * 1.2, 127);
		Aiming.Arms[s][2] = Aiming.Feet + FVector(46, Y * 0.4, 135);
		Aiming.Legs[s][0] = Aiming.Feet + FVector(0, Y * 0.4, 81);
		Aiming.Legs[s][1] = Aiming.Feet + FVector(20, Y * 0.4, 48);
		Aiming.Legs[s][2] = Aiming.Feet + FVector(-15, Y * 0.4, 20);
	}
	auto Across = [&](double Ahead, double Up) { return TraceBody(Anatomy, Aiming, Aiming.Feet + FVector(Ahead, -300, Up), Aiming.Feet + FVector(Ahead, 300, Up)); };
	TestTrue(TEXT("a forearm held forward is hit"), Is(Across(40, 133), ERegion::ArmL));
	TestTrue(TEXT("a raised knee is hit"), Is(Across(20, 50), ERegion::LegL));
	TestFalse(TEXT("nothing under a lifted foot"), Across(-12, 5).IsSet());
	TestFalse(TEXT("nor where the arm would hang"), TraceBody(Anatomy, Aiming, Aiming.Feet + FVector(-300, -40, 108), Aiming.Feet + FVector(300, -40, 108)).IsSet());
	const TOptional<FBodyHit> Through = Across(9, 139);
	TestTrue(TEXT("through the middle of the upper arm: bone"), Through && Through->Region == ERegion::ArmL && Through->bBone);

	FBodyPose Lean = Stand;
	Lean.Lean = 1;
	TestTrue(TEXT("leaning exposes the head to that side"), Is(Shoot(Lean, LeanReachCm, 170), ERegion::Head, EOrgan::Brain));
	TestFalse(TEXT("and takes it away from the middle"), Shoot(Lean, -5, 172).IsSet());

	for (const double Lie : { 1.0, -1.0 })
	{
		FBodyPose Down = Stand;
		Down.Lie = Lie;
		TestFalse(TEXT("a lying body is not hit at chest height"), Shoot(Down, 0, 120).IsSet());
		// The head centre is 10 cm beyond the eye line, forward when prone and backward when on the back.
		const FVector Head = Down.Feet + FRotator(0, Down.Yaw, 0).RotateVector(FVector(10 * Lie, 0, 0));
		TestTrue(TEXT("a lying head stays under the eyes"), Is(TraceBody(Anatomy, Down, Head + FVector(0, 0, 300), Head), ERegion::Head, EOrgan::Brain));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineReloadTest, "Flatline.Content.LiveReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineReloadTest::RunTest(const FString& Parameters)
{
	const FString Real = Content::GetMedicalDataDir();
	const FString Copy = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ReloadTest"));
	IFileManager::Get().DeleteDirectory(*Copy, false, true);
	FPlatformFileManager::Get().GetPlatformFile().CopyDirectoryTree(*Copy, *Real, true);
	FString Text;
	TArray<FString> Errors;
	const double Before = Content::GetMedicalTables()->Config.PainPerBrute;

	FFileHelper::LoadFileToString(Text, *(Copy / TEXT("pain.json")));
	FFileHelper::SaveStringToFile(Text.Replace(TEXT("\"per_brute\": "), TEXT("\"per_brute\": 7")), *(Copy / TEXT("pain.json")));
	TestTrue(TEXT("an edited table loads"), Content::ReloadMedicalTables(Copy, Errors));
	const double Edited = Content::GetMedicalTables()->Config.PainPerBrute;
	TestTrue(TEXT("and takes effect"), Edited != Before);

	FFileHelper::SaveStringToFile(TEXT("{ broken"), *(Copy / TEXT("pain.json")));
	TestFalse(TEXT("a broken file is refused"), Content::ReloadMedicalTables(Copy, Errors));
	TestTrue(TEXT("with a reason, keeping the old values"), Errors.Num() > 0 && Content::GetMedicalTables()->Config.PainPerBrute == Edited);

	TestTrue(TEXT("the real tables come back"), Content::ReloadMedicalTables(Real, Errors) && Content::GetMedicalTables()->Config.PainPerBrute == Before);
	IFileManager::Get().DeleteDirectory(*Copy, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineWeaponTableTest, "Flatline.Combat.WeaponTable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineWeaponTableTest::RunTest(const FString& Parameters)
{
	const TSharedRef<const Content::FMedicalTables> Tables = Content::GetMedicalTables();
	TestEqual(TEXT("four weapons"), Tables->Weapons.Num(), 4);
	TestFalse(TEXT("the pistol is the non-critical, one-handed exception"), Tables->Weapons[0].bTwoHanded || Tables->Weapons[0].Impact.bCritical);
	TestTrue(TEXT("rounds resolve to impact profiles"), Tables->Weapons[1].Impact.Brute == 16 && Tables->Weapons[1].Impact.bDeep);
	return true;
}

#endif
