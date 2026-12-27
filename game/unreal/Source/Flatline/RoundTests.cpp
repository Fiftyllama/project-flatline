// Win conditions (PLANNING_FRAMEWORK.md section 4).

#include "Misc/AutomationTest.h"
#include "MedicalTables.h"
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

	FPointRules Point;
	auto Stand = [&Point](int32 Seconds, int32 First, int32 Second)
	{
		const int32 Present[2] = { First, Second };
		for (int32 i = 0; i < Seconds * 10; ++i) Point.Step(0.1, 30, Present);
	};
	Stand(20, 1, 0);
	TestTrue(TEXT("a point is being taken"), Point.Side == 0 && Point.Taker == 1 && FMath::IsNearlyEqual(Point.Held, 20, 0.2));
	Stand(60, 1, 1);
	TestTrue(TEXT("an enemy in it stops the clock"), Point.bContested && Point.Side == 0 && FMath::IsNearlyEqual(Point.Held, 20, 0.2));
	Stand(11, 1, 0);
	TestEqual(TEXT("taken"), Point.Side, static_cast<uint8>(1));
	Stand(300, 0, 0);
	TestEqual(TEXT("it stays theirs when they leave"), Point.Side, static_cast<uint8>(1));
	Stand(20, 0, 1);
	Stand(10, 1, 0);
	TestTrue(TEXT("the holder drives the clock back"), Point.Side == 1 && Point.Taker == 2 && FMath::IsNearlyEqual(Point.Held, 10, 0.3));
	Stand(21, 0, 1);
	TestTrue(TEXT("the enemy can take it"), Point.Side == 2 && Point.Held == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineRoleSlotTest, "Flatline.Round.RoleSlots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineRoleSlotTest::RunTest(const FString& Parameters)
{
	Flatline::Content::FRoleSpec Rifleman, Leader, Doctor, Buyer;
	Leader.PerSquad = 1;
	Doctor.PerSide = 2;
	Doctor.OnePer = 15;
	Buyer.PerSide = 1;
	TestTrue(TEXT("no limit"), Rifleman.HasRoom(59, 7, 60));
	TestTrue(TEXT("one leader in each squad"), Leader.HasRoom(5, 0, 60) && !Leader.HasRoom(1, 1, 60));
	TestTrue(TEXT("one quartermaster a side"), Buyer.HasRoom(0, 0, 60) && !Buyer.HasRoom(1, 0, 60));
	TestTrue(TEXT("two doctors on a small side"), Doctor.HasRoom(1, 0, 10) && !Doctor.HasRoom(2, 0, 10));
	TestTrue(TEXT("four doctors for sixty"), Doctor.HasRoom(3, 0, 60) && !Doctor.HasRoom(4, 0, 60));
	return true;
}

#endif
