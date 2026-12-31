using UnrealBuildTool;

public class ALS : ModuleRules
{
	public ALS(ReadOnlyTargetRules target) : base(target)
	{
		// if (Target.bBuildEditor)
		// {
		// 	// Verify that all source files include all required dependencies.
		//
		// 	bUseUnity = false;
		// 	PCHUsage = PCHUsageMode.NoPCHs;
		// }

		// CppCompileWarningSettings.UnsafeTypeCastWarningLevel = WarningLevel.Warning;
		CppCompileWarningSettings.NonInlinedGenCppWarningLevel = WarningLevel.Warning;

		PublicDependencyModuleNames.AddRange([
			"Core", "CoreUObject", "Engine", "GameplayTags", "AnimGraphRuntime", "RigVM", "ControlRig", "Water"
		]);

		PrivateDependencyModuleNames.AddRange([
			"AnimationCore", "EngineSettings", "NetCore", "PhysicsCore", "Niagara"
		]);

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange([
				"MessageLog"
			]);
		}
	}
}