using UnrealBuildTool;

// Engine-agnostic medical core (ADR-002 / ADR-004): plain C++, depends on Core only.
// No UObject, no rendering — testable without the editor.
public class FlatlineMedical : ModuleRules
{
	public FlatlineMedical(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
