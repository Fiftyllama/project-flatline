using UnrealBuildTool;

public class FlatlineEditorTarget : TargetRules
{
	public FlatlineEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Flatline", "FlatlineMedical", "FlatlineContent" });
	}
}
