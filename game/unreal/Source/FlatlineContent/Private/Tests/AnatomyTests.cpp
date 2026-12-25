// Strict anatomical hits (medical-system-v1.md 2.5): an organ is hit only if the ray passes through its volume.

#include "Misc/AutomationTest.h"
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

	FBodyPose Crouch = Stand;
	Crouch.Stature = 122;
	TestFalse(TEXT("a crouch clears a standing head shot"), Shoot(Crouch, 0, 170).IsSet());
	TestTrue(TEXT("the crouched head is lower"), Is(Shoot(Crouch, 0, 116), ERegion::Head, EOrgan::Brain));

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
