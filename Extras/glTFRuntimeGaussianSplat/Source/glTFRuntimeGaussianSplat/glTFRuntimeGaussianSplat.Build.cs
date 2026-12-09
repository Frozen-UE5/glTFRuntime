using UnrealBuildTool;

public class glTFRuntimeGaussianSplat : ModuleRules
{
    public glTFRuntimeGaussianSplat(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "glTFRuntime", "Json" });
        PrivateDependencyModuleNames.Add("GaussianSplat");
    }
}
