using UnrealBuildTool;

public class DawnRunEditorTarget : TargetRules
{
	public DawnRunEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DawnRun");
	}
}
