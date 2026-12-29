// Bullets take time to arrive and fall on the way.

#include "Ballistics.h"
#include "MedicalTables.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Flatline;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineBallisticsTest, "Flatline.Combat.Ballistics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineBallisticsTest::RunTest(const FString& Parameters)
{
	const FVector Eye(0, 0, 160);
	TestTrue(TEXT("800 m/s falls about 69 cm over 300 m"), FMath::IsNearlyEqual(160 - Ballistics::At(Eye, FVector(80000, 0, 0), 0.375).Z, 69, 1));
	for (const Content::FWeaponSpec& Gun : Content::GetMedicalTables()->Weapons)
	{
		// Aimed ahead of a runner, the bullet passes through them at every distance it can reach.
		for (const double Share : { 0.1, 0.5, 0.95 })
		{
			const FVector Start(Gun.RangeCm * Share, 0, 120), Run(0, 500, 0);
			const FVector Velocity = (Ballistics::Lead(Eye, Start, Run, Gun.SpeedCm) - Eye).GetSafeNormal() * Gun.SpeedCm;
			const double Seconds = Start.X / Velocity.X;
			TestTrue(FString::Printf(TEXT("%s meets a runner at %.0f m"), *Gun.Name, Start.X / 100), FVector::Dist(Ballistics::At(Eye, Velocity, Seconds), Start + Run * Seconds) < 10);
		}
	}
	return true;
}

#endif
