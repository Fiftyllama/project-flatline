#include "Misc/AutomationTest.h"
#include "MedicalCore.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Flatline::Medical;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineBleedOverTimeTest, "Flatline.Medical.BleedOverTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFlatlineBleedOverTimeTest::RunTest(const FString& Parameters)
{
	FPatientState P;
	P.Wounds.Add({ FName("leg_l"), 120.f });
	const float Start = P.BloodMl;
	P.Tick(0.f);
	TestEqual(TEXT("A new wound removes no blood instantly"), P.BloodMl, Start);
	P.Tick(60.f);
	TestEqual(TEXT("One minute at 120 ml/min drains 120 ml"), P.BloodMl, Start - 120.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineDeepWoundPackingTest, "Flatline.Medical.DeepWoundNeedsPacking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFlatlineDeepWoundPackingTest::RunTest(const FString& Parameters)
{
	FPatientState P;
	FWound Deep{ FName("chest"), 200.f };
	Deep.bDeep = true;
	P.Wounds.Add(Deep);
	TestFalse(TEXT("A dressing does not hold on an unpacked deep wound"), P.Dress(0));
	TestTrue(TEXT("Still bleeding"), P.Wounds[0].IsBleeding());
	P.Pack(0);
	TestTrue(TEXT("Dressing holds after packing"), P.Dress(0));
	TestFalse(TEXT("Bleeding stopped"), P.Wounds[0].IsBleeding());
	return true;
}

#endif
