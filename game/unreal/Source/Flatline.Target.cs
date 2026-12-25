using UnrealBuildTool;

public class FlatlineTarget : TargetRules
{
	public FlatlineTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Flatline", "FlatlineMedical", "FlatlineContent" });
	}
}
