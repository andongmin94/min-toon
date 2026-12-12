"""Build an enclosed, fixed-exposure scene for an A/B test of Lumen diffuse GI.

The two emissive panels are the only light sources. Capture this same map with
MINTOON_LUMEN=0 and 1. Compare the unlit-by-default neutral props between the panels.
"""
import unreal

from mintoon import check_renderer, stylize_actor

ROOT = "/Game/MinToonLumen"
MAP = ROOT + "/L_MinToonLumen"


def create_lumen_scene():
    check_renderer()
    if not unreal.SystemLibrary.get_console_variable_int_value("r.GenerateMeshDistanceFields"):
        raise RuntimeError("Enable Generate Mesh Distance Fields and restart first.")
    if unreal.EditorAssetLibrary.does_directory_exist(ROOT):
        raise FileExistsError(f"{ROOT} already exists. Nothing was changed.")
    loading = unreal.EditorLoadingAndSavingUtils
    if loading.get_dirty_map_packages() or loading.get_dirty_content_packages():
        raise RuntimeError("Save or discard unsaved changes first.")
    world = loading.new_blank_map(save_existing_map=True)
    if not world:
        raise RuntimeError("Cannot create the Lumen validation level.")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    def spawn(cls, label, location, rotation=None):
        actor = actors.spawn_actor_from_class(cls, unreal.Vector(*location), rotation or unreal.Rotator())
        if not actor:
            raise RuntimeError(f"Cannot create {label}.")
        actor.set_actor_label(label)
        return actor

    def prop(label, location, scale, *, shape="Cube", glow=None):
        actor = spawn(unreal.StaticMeshActor, label, location)
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/" + shape))
        actor.set_actor_scale3d(unreal.Vector(*scale))
        instance, = stylize_actor(actor, ROOT + "/Look", outline=False)
        lib = unreal.MaterialEditingLibrary
        lib.set_material_instance_vector_parameter_value(instance, "BaseColor", unreal.LinearColor(0.48, 0.48, 0.48, 1))
        if glow:
            comp.set_emissive_light_source(True)
            lib.set_material_instance_vector_parameter_value(instance, "EmissiveColor", unreal.LinearColor(*glow, 1))
        lib.update_material_instance(instance)
        if not unreal.EditorAssetLibrary.save_loaded_asset(instance, only_if_is_dirty=False):
            raise RuntimeError(f"Cannot save {label}.")

    prop("Floor", (0, 0, -10), (5, 4, 0.2))
    prop("Ceiling", (0, 0, 310), (5, 4, 0.2))
    for sign in (-1, 1):
        prop("Front" if sign == 1 else "Back", (sign * 260, 0, 150), (0.2, 4, 3))
        prop("Right" if sign == 1 else "Left", (0, sign * 210, 150), (5, 0.2, 3))
    prop("Warm panel", (-110, 185, 130), (2, 0.2, 2.3), glow=(3, 0.42, 0.13))
    prop("Cool panel", (-110, -185, 130), (2, 0.2, 2.3), glow=(0.13, 0.55, 3))
    prop("Sphere", (-95, 63, 54), (1.08, 1.08, 1.08), shape="Sphere")
    prop("Box", (-85, -64, 54), (0.94, 0.94, 1.08))

    volume = spawn(unreal.PostProcessVolume, "Fixed exposure", (0, 0, 0))
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for name, value in (
        ("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
        ("auto_exposure_apply_physical_camera_exposure", False),
        ("auto_exposure_bias", 0.0),
        ("bloom_intensity", 0.0),
        ("vignette_intensity", 0.0),
        ("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.LUMEN),
        ("reflection_method", unreal.ReflectionMethod.NONE),
        ("lumen_final_gather_quality", 2.0),
    ):
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    volume.set_editor_property("settings", settings)
    spawn(unreal.PlayerStart, "Player Start", (0, 3000, 0))
    eye = (205, 0, 120)
    rotation = unreal.MathLibrary.find_look_at_rotation(unreal.Vector(*eye), unreal.Vector(-110, 0, 85))
    camera = spawn(unreal.CameraActor, "Lightbox", eye, rotation)
    camera.camera_component.set_field_of_view(76)
    camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)
    if not loading.save_map(world, MAP):
        raise RuntimeError(f"Cannot save {MAP}.")
    unreal.log(f"MinToon: created {MAP}.")


if __name__ == "__main__":
    create_lumen_scene()
