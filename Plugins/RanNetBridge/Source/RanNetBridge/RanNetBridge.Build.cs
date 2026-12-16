using UnrealBuildTool;

public class RanNetBridge : ModuleRules
{
	public RanNetBridge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Sockets",
			"Networking",
			"Slate",
			"SlateCore",
			"UMG",
			"Niagara",
			"Json",
			"RHI",
			"RenderCore"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"StaticMeshDescription",
				"SkeletalMeshDescription",
				"MeshDescription",
				"MeshDescriptionOperations",
				"MaterialEditor",
				"NiagaraEditor",
				"AssetTools",
				"AssetRegistry"
			});
		}
	}
}
