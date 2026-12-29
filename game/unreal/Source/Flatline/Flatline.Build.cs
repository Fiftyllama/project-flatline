using UnrealBuildTool;

public class Flatline : ModuleRules
{
	public Flatline(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		SetupIrisSupport(Target);
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "NetCore", "Slate", "SlateCore", "ApplicationCore", "Sockets", "MeshDescription", "StaticMeshDescription", "FlatlineMedical", "FlatlineContent", "SkeletalMeshDescription", "AnimationCore" });
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("SkeletalMeshUtilitiesCommon"); // ArtBuilder
		}
	}
}
