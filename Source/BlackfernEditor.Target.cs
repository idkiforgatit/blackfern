using UnrealBuildTool;

public class BlackfernEditorTarget : TargetRules
{
	public BlackfernEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Blackfern");
	}
}
