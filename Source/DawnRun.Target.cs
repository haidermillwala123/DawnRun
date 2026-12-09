using UnrealBuildTool;

public class DawnRunTarget : TargetRules
{
	public DawnRunTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DawnRun");
	}
}
