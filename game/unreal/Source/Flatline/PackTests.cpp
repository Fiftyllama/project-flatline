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

	// Ammunition
	for (const Content::FWeaponSpec& Weapon : Tables.Weapons)
	{
		TestTrue(TEXT("a gun comes loaded, one in the chamber"), FPackItem::Make(Weapon.Item).bChambered && FPackItem::Make(Weapon.Item).Rounds == Weapon.Magazine - 1);
	}
	TestEqual(TEXT("pistol and SMG share a calibre"), Tables.Items[TEXT("mag_pistol")].Calibre, Tables.Items[TEXT("mag_smg")].Calibre);
	TestNotEqual(TEXT("rifle rounds are another"), Tables.Items[TEXT("mag_pistol")].Calibre, Tables.Items[TEXT("mag_rifle")].Calibre);
	TArray<FPackItem> Ammo;
	FPackGrid::Add(Ammo, TEXT("mag_rifle"), 2);
	Ammo[0].Rounds = 1;
	Ammo[1].Rounds = 4;
	TestEqual(TEXT("the fullest magazine goes in"), FPackGrid::BestMag(Ammo, TEXT("mag_rifle")), 1);
	TestEqual(TEXT("not one for another gun"), FPackGrid::BestMag(Ammo, TEXT("mag_mg")), static_cast<int32>(INDEX_NONE));
	Ammo[0].Filling = 1;
	FPackGrid::Add(Ammo, TEXT("pack_small"), 10);
	TestFalse(TEXT("small rounds do not fit a rifle magazine"), FPackGrid::FillOne(Ammo));
	FPackGrid::Add(Ammo, TEXT("pack_rifle"), 10);
	FPackGrid::Add(Ammo, TEXT("rounds_rifle"), 1);
	TestTrue(TEXT("loose rounds go first"), FPackGrid::FillOne(Ammo) && FPackGrid::Count(Ammo, TEXT("rounds_rifle")) == 0 && FPackGrid::Count(Ammo, TEXT("pack_rifle")) == 10);
	while (FPackGrid::FillOne(Ammo)) {}
	TestTrue(TEXT("filled to the top, no round lost"), Ammo[0].Rounds == 6 && FPackGrid::Count(Ammo, TEXT("pack_rifle")) == 6);
	while (FPackGrid::EmptyOne(Ammo)) {}
	TestTrue(TEXT("emptied into loose rounds"), Ammo[0].Rounds == 0 && FPackGrid::Count(Ammo, TEXT("rounds_rifle")) == 6);
	TArray<FPackItem> Joined;
	FPackGrid::Add(Joined, TEXT("dressing"), 3);
	FPackItem More = FPackItem::Make(TEXT("dressing"), 3);
	FPackGrid::PutAt(Joined, More, FIntPoint(0, 0), false);
	TestTrue(TEXT("a stack joins another and the rest stays in hand"), Joined.Num() == 1 && Joined[0].Count == 4 && More.Count == 2);
	FPackItem Rifle = FPackItem::Make(TEXT("rifle"));
	Rifle.Rounds = 2;
	FPackGrid::PutAt(Joined, Rifle, FIntPoint(0, 0), false);
	TestTrue(TEXT("not onto something else"), Rifle.Count == 1 && Joined.Num() == 1);
	FPackGrid::Put(Joined, Rifle);
	TestTrue(TEXT("a gun keeps its magazine as it is"), Rifle.Count == 0 && Joined.Last().Rounds == 2 && Joined.Last().bMag);
	return true;
}

#endif
