using UnrealBuildTool;

public class DawnRun : ModuleRules
{
	public DawnRun(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "NetCore", "AIModule", "NavigationSystem",
			"HTTP", "Json", "JsonUtilities", "Slate", "SlateCore"
		});
	}
}
