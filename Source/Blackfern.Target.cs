using UnrealBuildTool;

public class BlackfernTarget : TargetRules
{
	public BlackfernTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Blackfern");
	}
}
