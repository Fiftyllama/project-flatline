using UnrealBuildTool;

public class Flatline : ModuleRules
{
	public Flatline(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		SetupIrisSupport(Target);
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "NetCore", "Slate", "SlateCore", "ApplicationCore", "Sockets", "MeshDescription", "StaticMeshDescription", "FlatlineMedical", "FlatlineContent", "SkeletalMeshDescription", "AnimationCore" });
		bool bSdl = Target.Platform == UnrealTargetPlatform.Linux && Target.Type != TargetType.Server;
		PrivateDefinitions.Add("FLATLINE_SDL=" + (bSdl ? "1" : "0")); // FlatlineSettings: choosing the monitor under Wayland
		if (bSdl)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
		}
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("SkeletalMeshUtilitiesCommon"); // ArtBuilder
		}
	}
}
