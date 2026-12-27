using System.IO;
using UnrealBuildTool;

// Loads the canonical content tables (tools/medsim/data) into the medical core's config.
// Kept apart from FlatlineMedical so the core itself stays free of file and JSON code.
public class FlatlineContent : ModuleRules
{
	public FlatlineContent(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "FlatlineMedical" });
		PrivateDependencyModuleNames.Add("Json");

		// Copies for packaged builds. Generated and git-ignored: edit the originals.
		string Canonical = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../../../tools/medsim/data"));
		foreach (string Table in new string[] { "physiology", "organs", "revive_rules", "wounds", "blood_types", "impact_profiles", "anatomy", "weapons", "pain", "items", "care", "roles", "drugs", "round", "supply", "devices" })
		{
			string Source = Path.Combine(Canonical, Table + ".json");
			ExternalDependencies.Add(Source);
			RuntimeDependencies.Add("$(ProjectDir)/Content/MedicalData/" + Table + ".json", Source, StagedFileType.UFS);
		}
	}
}
