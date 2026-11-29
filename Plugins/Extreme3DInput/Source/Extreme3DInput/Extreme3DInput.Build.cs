using UnrealBuildTool;

public class Extreme3DInput : ModuleRules
{
	public Extreme3DInput(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "ApplicationCore", "InputCore", "InputDevice"
		});

		if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			PublicFrameworks.AddRange(new string[] { "IOKit", "CoreFoundation" });
		}
	}
}
