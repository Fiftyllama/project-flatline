#include "Flatline.h"
#include "Misc/EngineVersion.h"
#include "Misc/NetworkVersion.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogFlatline);

class FFlatlineModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// The engine compares build numbers too, which a source-built engine leaves at 0: its server would refuse clients of the same launcher engine.
		// Who may play together: same engine version, same ProjectVersion (DefaultGame.ini). Raise ProjectVersion when old clients must stay out.
		FNetworkVersion::GetLocalNetworkVersionOverride.BindLambda([]
		{
			const FEngineVersion& Engine = FEngineVersion::Current();
			const FString Version = FString::Printf(TEXT("flatline %s engine %d.%d.%d"), *FNetworkVersion::GetProjectVersion(), Engine.GetMajor(), Engine.GetMinor(), Engine.GetPatch());
			UE_LOG(LogFlatline, Log, TEXT("Network version: %s"), *Version);
			return FCrc::StrCrc32(*Version);
		});
	}

	virtual void ShutdownModule() override
	{
		FNetworkVersion::GetLocalNetworkVersionOverride.Unbind();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FFlatlineModule, Flatline, "Flatline");
