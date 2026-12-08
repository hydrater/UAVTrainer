using UnrealBuildTool;

public class UAVTrainerTarget : TargetRules
{
	public UAVTrainerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("UAVTrainer");
	}
}
