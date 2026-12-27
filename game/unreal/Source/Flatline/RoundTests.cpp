// Win conditions (PLANNING_FRAMEWORK.md section 4).

#include "Misc/AutomationTest.h"
#include "Round.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineRoundTest, "Flatline.Round.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineRoundTest::RunTest(const FString& Parameters)
{
	const int32 None[2] = { 0, 0 }, Both[2] = { 3, 3 }, OnSecond[2] = { 0, 1 };
	auto Run = [](FRoundRules& Round, int32 Seconds, const int32 (&Attackers)[2], const int32 (&Defenders)[2], const int32 (&Conscious)[2])
	{
		for (int32 i = 0; i < Seconds * 10; ++i) Round.Step(0.1, 60, Attackers, Defenders, Conscious);
	};

	FRoundRules Round;
	const int32 Alone[2] = { 1, 0 };
	Run(Round, 100, OnSecond, None, Alone);
	TestTrue(TEXT("nothing is won before both sides are there"), !Round.bBegan && Round.Winner == 0 && Round.Held[1] == 0);
	Run(Round, 30, OnSecond, None, Both);
	TestTrue(TEXT("holding counts up"), FMath::IsNearlyEqual(Round.Held[1], 30, 0.2) && Round.Held[0] == 0);
	Run(Round, 100, OnSecond, OnSecond, Both);
	TestTrue(TEXT("a defender stops the clock"), Round.bContested[1] && FMath::IsNearlyEqual(Round.Held[1], 30, 0.2) && Round.Winner == 0);
	Run(Round, 10, None, OnSecond, Both);
	TestTrue(TEXT("it runs back without attackers"), FMath::IsNearlyEqual(Round.Held[1], 20, 0.2));
	Run(Round, 39, OnSecond, None, Both);
	TestEqual(TEXT("not yet"), Round.Winner, static_cast<uint8>(0));
	Run(Round, 2, OnSecond, None, Both);
	TestTrue(TEXT("base taken"), Round.Winner == 1 && Round.Why == ERoundEnd::BaseTaken);

	FRoundRules Fall;
	Run(Fall, 1, None, None, Both);
	const int32 SecondLeft[2] = { 0, 1 };
	Run(Fall, 1, None, None, SecondLeft);
	TestTrue(TEXT("nobody conscious loses"), Fall.Winner == 2 && Fall.Why == ERoundEnd::Collapse);
	FRoundRules Draw;
	Run(Draw, 1, None, None, Both);
	Run(Draw, 1, None, None, None);
	TestEqual(TEXT("both at once is a draw"), Draw.Winner, static_cast<uint8>(3));
	return true;
}

#endif
