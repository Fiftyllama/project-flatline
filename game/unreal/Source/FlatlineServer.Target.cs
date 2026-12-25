using UnrealBuildTool;

// Requires a source-built engine (launcher engines cannot build Server targets). See ADR-004.
public class FlatlineServerTarget : TargetRules
{
	public FlatlineServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Flatline", "FlatlineMedical", "FlatlineContent" });
	}
}
