// Link the editor modules used to author and verify cooked Blueprints.
using UnrealBuildTool;

public class FSD : ModuleRules
{
    // Keep all native code on the authoring side.
    public FSD(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "BlueprintGraph", "KismetCompiler",
            "AssetRegistry", "UMG", "UMGEditor", "Slate", "SlateCore", "RenderCore"
        });
    }
}
