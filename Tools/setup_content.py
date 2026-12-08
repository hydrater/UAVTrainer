"""Generates the binary assets (materials, sounds, Blueprints, map) inside the Unreal Editor.

The results are committed, so this only needs to run after changing it:
  UnrealEditor-Cmd.exe <path>/UAVTrainer.uproject -run=pythonscript -script=<path>/Tools/setup_content.py
It deletes and recreates everything under /Game/UAV.
"""
from pathlib import Path

import unreal

ROOT = "/Game/UAV"
AUDIO_SOURCE = Path(__file__).resolve().parent.parent / "RawAssets" / "Audio"
LOOPS = {"S_Engine", "S_Wind", "S_Radio"}

tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
materials = unreal.MaterialEditingLibrary


def new_material(name):
    return tools.create_asset(name, f"{ROOT}/Materials", unreal.Material, unreal.MaterialFactoryNew())


def node(material, cls, x, y, **properties):
    expression = materials.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        expression.set_editor_property(key, value)
    return expression


def constant(material, value, prop, y):
    expression = node(material, unreal.MaterialExpressionConstant, -300, y, r=value)
    materials.connect_material_property(expression, "", prop)


def build_materials():
    terrain = new_material("M_Terrain")
    color = node(terrain, unreal.MaterialExpressionVertexColor, -700, -200)
    position = node(terrain, unreal.MaterialExpressionWorldPosition, -1100, 100)
    # Fine grain so the ground reads at the camera's narrow zoom.
    grain = node(terrain, unreal.MaterialExpressionNoise, -700, 100,
                 scale=0.0016, levels=3, output_min=0.65, output_max=1.35,
                 noise_function=unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU, turbulence=False)
    materials.connect_material_expressions(position, "", grain, "Position")
    multiply = node(terrain, unreal.MaterialExpressionMultiply, -350, -100)
    materials.connect_material_expressions(color, "", multiply, "A")
    materials.connect_material_expressions(grain, "", multiply, "B")
    materials.connect_material_property(multiply, "", unreal.MaterialProperty.MP_BASE_COLOR)
    constant(terrain, 0.95, unreal.MaterialProperty.MP_ROUGHNESS, 200)
    constant(terrain, 0.1, unreal.MaterialProperty.MP_SPECULAR, 300)

    water = new_material("M_Water")
    tint = node(water, unreal.MaterialExpressionConstant3Vector, -300, -100,
                constant=unreal.LinearColor(0.006, 0.035, 0.055, 1.0))
    materials.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    constant(water, 0.12, unreal.MaterialProperty.MP_ROUGHNESS, 100)

    particle = new_material("M_Particle")
    particle.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    particle.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    particle.set_editor_property("used_with_instanced_static_meshes", True)
    data = node(particle, unreal.MaterialExpressionPerInstanceCustomData3Vector, -300, 0, data_index=0)
    # Fade towards the silhouette so spheres read as soft glows.
    rim = node(particle, unreal.MaterialExpressionFresnel, -500, 200, exponent=1.0, base_reflect_fraction=0.0)
    core = node(particle, unreal.MaterialExpressionOneMinus, -300, 200)
    materials.connect_material_expressions(rim, "", core, "")
    soft = node(particle, unreal.MaterialExpressionMultiply, -100, 0)
    materials.connect_material_expressions(data, "", soft, "A")
    materials.connect_material_expressions(core, "", soft, "B")
    materials.connect_material_property(soft, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    for material in (terrain, water, particle):
        materials.recompile_material(material)


def import_audio():
    files = sorted(AUDIO_SOURCE.glob("*.wav"))
    if not files:
        raise RuntimeError("No WAV files; run Tools/generate_audio.py first")
    tasks = []
    for file in files:
        task = unreal.AssetImportTask()
        task.set_editor_properties({"filename": str(file), "destination_path": f"{ROOT}/Audio",
                                    "automated": True, "replace_existing": True, "save": False})
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    for file in files:
        sound = library.load_asset(f"{ROOT}/Audio/{file.stem}")
        if sound is None:
            raise RuntimeError(f"Import failed: {file.name}")
        sound.set_editor_property("looping", file.stem in LOOPS)


def new_blueprint(name, parent):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    return tools.create_asset(name, f"{ROOT}/Blueprints", unreal.Blueprint, factory)


def build_blueprints():
    uav = new_blueprint("BP_UAV", unreal.load_class(None, "/Script/UAVTrainer.UAVPawn"))
    unreal.BlueprintEditorLibrary.compile_blueprint(uav)
    mode = new_blueprint("BP_UAVGameMode", unreal.load_class(None, "/Script/UAVTrainer.UAVGameMode"))
    defaults = unreal.get_default_object(mode.generated_class())
    defaults.set_editor_property("uav_class", uav.generated_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(mode)


def spawn(cls, location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0)):
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, location, rotation)


def build_map():
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(f"{ROOT}/Maps/L_Kestrel"):
        raise RuntimeError("Could not create the map")

    sun = spawn(unreal.DirectionalLight, rotation=unreal.Rotator(roll=0, pitch=-38, yaw=35))
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_editor_properties({"intensity": 6.0, "atmosphere_sun_light": True,
                                 "dynamic_shadow_distance_movable_light": 90000.0, "dynamic_shadow_cascades": 4})

    spawn(unreal.SkyAtmosphere)
    spawn(unreal.VolumetricCloud)

    sky = spawn(unreal.SkyLight, unreal.Vector(0, 0, 40000)).get_component_by_class(unreal.SkyLightComponent)
    sky.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.set_editor_property("real_time_capture", True)

    fog = spawn(unreal.ExponentialHeightFog).get_component_by_class(unreal.ExponentialHeightFogComponent)
    fog.set_editor_properties({"fog_density": 0.002, "fog_height_falloff": 0.05, "start_distance": 150000.0})

    # Builds the 3D world on load, so the editor viewport shows what the game shows.
    spawn(unreal.load_class(None, "/Script/UAVTrainer.TerrainActor"))

    levels.save_current_level()


def main():
    if library.does_directory_exist(ROOT):
        library.delete_directory(ROOT)
    build_materials()
    import_audio()
    build_blueprints()
    library.save_directory(ROOT, only_if_is_dirty=False, recursive=True)
    build_map()
    unreal.log("UAVSETUP COMPLETE")


main()
