using System.IO;
using UnrealBuildTool;

public class SpacePuck : ModuleRules
{
	public SpacePuck(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"LevelEditor",
			"DeveloperSettings",
		});

		// hidapi, built here with the hidraw backend (no libusb dependency).
		string HidapiDir = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "ThirdParty", "Hidapi"));
		PublicIncludePaths.Add(Path.Combine(HidapiDir, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(HidapiDir, "lib", "Linux", "libhidapi-hidraw.a"));
	}
}
