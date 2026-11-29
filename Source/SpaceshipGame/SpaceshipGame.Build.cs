using UnrealBuildTool;

public class SpaceshipGame : ModuleRules
{
	public SpaceshipGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "SQLiteCore", "Slate", "SlateCore", "ApplicationCore", "ProceduralMeshComponent" });
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput"
		});
	}
}
