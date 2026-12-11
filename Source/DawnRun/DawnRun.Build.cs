using UnrealBuildTool;

public class DawnRun : ModuleRules
{
	public DawnRun(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Each .cpp keeps its own anonymous-namespace helpers (Amber, Quiet...); unity merging makes them clash.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "NetCore", "AIModule", "NavigationSystem",
			"HTTP", "Json", "JsonUtilities", "Slate", "SlateCore"
		});
	}
}
