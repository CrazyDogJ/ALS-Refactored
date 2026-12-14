using UnrealBuildTool;

public class ALSExtend : ModuleRules
{
    public ALSExtend(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core", 
                "ALS", 
                "ALSCamera", 
                "Water", 
                "MotionWarping", 
                "GameplayAbilities",
                "GameplayTags",
                "AIModule",
                "RigVM",
                "ControlRig",
                "PhysicsCore",
                "AnimGraphRuntime",
            }
        );

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "CoreUObject",
                "NetCore",
                "IrisCore", // NetToken round trips in movement automation tests
                "Chaos",
                "ChaosCore",
                "RHI",
                "Engine",
                "Slate",
                "SlateCore"
            }
        );
    }
}