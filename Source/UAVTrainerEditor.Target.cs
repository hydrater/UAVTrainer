using UnrealBuildTool;

public class UAVTrainerEditorTarget : TargetRules
{
	public UAVTrainerEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("UAVTrainer");
	}
}
