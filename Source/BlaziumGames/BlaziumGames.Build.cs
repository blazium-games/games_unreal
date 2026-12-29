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
		if (PlatformName == "HTML5" || PlatformName == "WebGPU" || PlatformName == "Wasm")
		{
			PublicDefinitions.Add("BLAZIUM_WEB=1");
			string Bridge = System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory, "..", "..", "Web", "blazium_bridge.js")).Replace('\\', '/');
			if (PlatformName == "Wasm")
			{
				// UE 5.9 forwards dash-prefixed system libraries to em++. A .js file
				// listed alongside archives would instead become a linker input.
				ExternalDependencies.Add(Bridge);
				PublicSystemLibraries.Add("--js-library=" + Bridge);
			}
			else
			{
				PublicAdditionalLibraries.Add(Bridge);
				RuntimeDependencies.Add("$(PluginDir)/Web/blazium_bridge.js");
			}
		}
	}
}
