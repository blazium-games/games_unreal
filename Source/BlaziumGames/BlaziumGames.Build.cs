using UnrealBuildTool;

public class BlaziumGames : ModuleRules
{
	public BlaziumGames(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"DeveloperSettings",
			"Engine",
			"HTTP",
			"Json",
			"SlateCore",
		});
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "ImageCore", "InputCore", "Projects", "Slate" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			RuntimeDependencies.Add("$(PluginDir)/Binaries/Win64/blazium_api64.dll");
			PublicDelayLoadDLLs.Add("blazium_api64.dll");
			PublicSystemLibraries.Add("crypt32.lib");
			PublicSystemLibraries.Add("winhttp.lib");
		}
		else if (Target.Platform == UnrealTargetPlatform.Linux || Target.Platform == UnrealTargetPlatform.LinuxArm64)
		{
			RuntimeDependencies.Add("$(PluginDir)/Binaries/" + Target.Platform.ToString() + "/libblazium_api.so");
		}
		string PlatformName = Target.Platform.ToString();
		if (PlatformName == "HTML5" || PlatformName == "WebGPU")
		{
			PublicDefinitions.Add("BLAZIUM_WEB=1");
			string Bridge = System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory, "..", "..", "Web", "blazium_bridge.js")).Replace('\\', '/');
			PublicAdditionalLibraries.Add(Bridge);
			RuntimeDependencies.Add("$(PluginDir)/Web/blazium_bridge.js");
		}
	}
}
