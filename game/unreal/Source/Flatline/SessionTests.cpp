#include "Misc/AutomationTest.h"
#include "Session.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlatlineAddressTest, "Flatline.Session.Address", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFlatlineAddressTest::RunTest(const FString&)
{
	using namespace Flatline::Session;
	FString Host;
	int32 Port = 0;
	TestTrue(TEXT("plain address"), ParseAddress(TEXT(" 192.168.1.20 "), Host, Port) && Host == TEXT("192.168.1.20") && Port == 7777);
	TestTrue(TEXT("with a port"), ParseAddress(TEXT("servo:7780"), Host, Port) && Host == TEXT("servo") && Port == 7780);
	TestTrue(TEXT("version 6"), ParseAddress(TEXT("[::1]:7780"), Host, Port) && Host == TEXT("[::1]") && Port == 7780);
	for (const TCHAR* Bad : { TEXT(""), TEXT(":7777"), TEXT("servo:"), TEXT("servo:0"), TEXT("servo:70000"), TEXT("servo:abc"), TEXT("a b"), TEXT("/Game/Maps/Front"), TEXT("[::1") })
	{
		TestFalse(FString::Printf(TEXT("refuses \"%s\""), Bad), ParseAddress(Bad, Host, Port));
	}
	TestTrue(TEXT("no password sends nothing"), Scramble(FString()).IsEmpty());
	TestFalse(TEXT("the password is not sent as typed"), Scramble(TEXT("secret")).Contains(TEXT("secret")));
	return true;
}

#endif
