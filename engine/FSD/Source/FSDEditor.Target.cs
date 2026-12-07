// Build the authoring module in the game's script namespace.
using UnrealBuildTool;

public class FSDEditorTarget : TargetRules
{
    // Compile the editor tools without creating a game-side module.
    public FSDEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("FSD");
    }
}
