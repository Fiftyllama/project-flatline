// Grid pack rules, and every role's kit against the pack it has to fit in.

#include "Brain.h"
#include "MedicalTables.h"
#include "Misc/AutomationTest.h"
#include "PackComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Flatline;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlinePackTest, "Flatline.Items.Pack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlinePackTest::RunTest(const FString& Parameters)
{
	const Content::FMedicalTables& Tables = *Content::GetMedicalTables();
	for (const Content::FRoleSpec& Role : Tables.Roles)
	{
		TArray<FPackItem> Items;
		for (const TPair<FName, int32>& Entry : Role.Kit)
		{
			TestEqual(FString::Printf(TEXT("%s kit fits: %s"), *Role.Name, *Entry.Key.ToString()), FPackGrid::Add(Items, Entry.Key, Entry.Value), 0);
		}
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			TestTrue(TEXT("nothing overlaps"), FPackGrid::Fits(Items, Items[i], i));
		}
	}

	const FName Dressing(TEXT("dressing"));
	const int32 Stack = Tables.Items[Dressing].Stack;
	const int32 Capacity = Stack * Tables.PackGrid.X * Tables.PackGrid.Y;
	TArray<FPackItem> Items;
	TestEqual(TEXT("a full pack returns the rest"), FPackGrid::Add(Items, Dressing, Capacity + 3), 3);
	TestTrue(TEXT("taking one leaves room for exactly one"), FPackGrid::Take(Items, Dressing) && FPackGrid::Add(Items, Dressing, 2) == 1);
	TestFalse(TEXT("an absent item cannot be taken"), FPackGrid::Take(Items, TEXT("splint")));

	FOrganPart Brain;
	Brain.Item = TEXT("brain");
	Brain.Damage = 100;
	TestFalse(TEXT("storage keeps a ruined brain"), ABrainStorage::IsReady(Brain));
	ABrainStorage::Repair(Brain, 60);
	TestEqual(TEXT("repaired at the table's rate"), static_cast<double>(Brain.Damage), 100 - Tables.Config.BrainRepairPerMin, 0.01);
	ABrainStorage::Repair(Brain, 60 * 100 / Tables.Config.BrainRepairPerMin);
	TestTrue(TEXT("whole again in the end, never better"), ABrainStorage::IsReady(Brain) && Brain.Damage == 0);
	TArray<FPackItem> Loose, Cooled;
	FPackGrid::StoreOrgan(Loose, Brain);
	FPackGrid::Add(Cooled, TEXT("cooler"), 1);
	FPackGrid::StoreOrgan(Cooled, Brain);
	Loose[0].Decay(60);
	Cooled[0].Decay(60);
	TestTrue(TEXT("a loose brain decays, a cooled one does not"), Loose[0].Parts[0].Damage > 0 && Cooled[0].Parts[0].Damage == 0);

	TArray<FPackItem> Splints;
	FPackGrid::Add(Splints, TEXT("splint"), 1);
	FPackItem Turned = Splints[0];
	Turned.bTurned = true;
	Turned.X = Tables.PackGrid.X - 1;
	TestFalse(TEXT("a turned item may not stick out of the pack"), FPackGrid::Fits(Splints, Turned, 0));
	--Turned.X;
	TestTrue(TEXT("but fits one cell further in"), FPackGrid::Fits(Splints, Turned, 0));
	return true;
}

#endif
