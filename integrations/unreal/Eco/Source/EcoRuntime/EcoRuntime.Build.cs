using UnrealBuildTool;
using System.IO;

public class EcoRuntime : ModuleRules
{
    public EcoRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.Add("Projects");
        string root = Path.Combine(PluginDirectory, "ThirdParty", "Eco");
        PrivateIncludePaths.Add(Path.Combine(root, "include"));
        string platform = Target.Platform.ToString();
        string bin = Path.Combine(root, platform);
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicAdditionalLibraries.Add(Path.Combine(bin, "eco_native.lib"));
            PublicDelayLoadDLLs.Add("eco_native.dll");
            RuntimeDependencies.Add("$(TargetOutputDir)/eco_native.dll", Path.Combine(bin, "eco_native.dll"));
        }
        else if (Target.Platform == UnrealTargetPlatform.Linux)
        {
            PublicAdditionalLibraries.Add(Path.Combine(bin, "libeco_native.so"));
            PublicRuntimeLibraryPaths.Add(bin);
            RuntimeDependencies.Add("$(TargetOutputDir)/libeco_native.so", Path.Combine(bin, "libeco_native.so"));
        }
        else if (Target.Platform == UnrealTargetPlatform.Mac)
        {
            PublicAdditionalLibraries.Add(Path.Combine(bin, "libeco_native.dylib"));
            PublicRuntimeLibraryPaths.Add(bin);
            RuntimeDependencies.Add("$(TargetOutputDir)/libeco_native.dylib", Path.Combine(bin, "libeco_native.dylib"));
        }
        else throw new BuildException("Eco native library is not configured for " + platform);
    }
}
