"""Create a VRM + stylized background map in the disposable UE 5.9 validation project.

Requires the VRM4U plugin in Tests/Project/Plugins (not part of MinToon) and the
MINTOON_VRM environment variable pointing at a .vrm file. Content goes to /Game/MinToonVRM.
MINTOON_SECOND_VRM adds a second model with an independent set of instances.
"""
import os

import unreal

from mintoon import apply_lighting_preset, check_renderer, stylize_actor

LIB = unreal.MaterialEditingLibrary


ROOT = "/Game/MinToonVRM"
MAP_PATH = ROOT + "/L_MinToonVRM"
STYLE_ROOT = ROOT + "/Look"

# (label, engine mesh, location, scale, tint) for a small stylized set around the character.
SET_PIECES = (
    ("Ground", "Cube", (0, 0, -10), (30, 30, 0.2), (0.36, 0.55, 0.28)),
    ("Path", "Cube", (0, 0, -8), (30, 3, 0.2), (0.72, 0.62, 0.45)),
    ("Pillar A", "Cylinder", (-400, -350, 150), (1.2, 1.2, 3), (0.86, 0.80, 0.70)),
    ("Pillar B", "Cylinder", (-400, 350, 150), (1.2, 1.2, 3), (0.86, 0.80, 0.70)),
    ("Tree A", "Cone", (-700, -650, 175), (3, 3, 3.5), (0.20, 0.45, 0.25)),
    ("Tree B", "Cone", (-750, 600, 200), (3.5, 3.5, 4), (0.22, 0.50, 0.30)),
    ("Crate", "Cube", (-150, 300, 40), (0.8, 0.8, 0.8), (0.70, 0.35, 0.22)),
    ("Rock", "Sphere", (-250, -280, 20), (1.2, 1.0, 0.6), (0.55, 0.55, 0.60)),
)
CAMERAS = (
    ("Camera Front X", (380, 0, 120)),
    ("Camera Front Y", (0, 380, 120)),
    ("Camera Front -Y", (0, -380, 120)),
    ("Camera Wide", (900, 500, 350)),
)


def _spawn(actors, actor_class, label, location, rotation=None):
    actor = actors.spawn_actor_from_class(actor_class, unreal.Vector(*location), rotation or unreal.Rotator())
    if actor is None:
        raise RuntimeError(f"Could not create {label}.")
    actor.set_actor_label(label)
    return actor


def _import_model(vrm_path, folder):
    imported = unreal.VrmImporterBPFunctionLibrary.import_vrm_file_with_options(
        vrm_path, folder + "/VRM_Character", unreal.ImportOptionData())
    mesh = imported.get_editor_property("skeletal_mesh") if imported else None
    if mesh is None:
        raise RuntimeError(f"VRM4U did not produce a skeletal mesh for {vrm_path}. Inspect the Output Log.")
    pose = imported.get_editor_property("pose_face")
    if pose:
        error = unreal.MinToonLibrary.refresh_face_pose(pose)
        if error:
            raise RuntimeError(str(error))
        unreal.log(f"MinToon: verified face pose {pose.get_name()} against its source animation.")
    if not unreal.EditorAssetLibrary.save_directory(folder, only_if_is_dirty=False, recursive=True):
        raise RuntimeError("Could not save the imported VRM assets.")
    return mesh


def _parameters(instance, kind):
    return {str(p.get_editor_property("parameter_info").get_editor_property("name")):
            p.get_editor_property("parameter_value")
            for p in instance.get_editor_property(kind + "_parameter_values")}


def _verify_surface(original, instance, label, slot, outline):
    textures = _parameters(original, "texture")
    scalars = _parameters(original, "scalar")
    main = textures.get("mtoon_tex_MainTex") or textures.get("gltf_tex_diffuse")
    if main and main != LIB.get_material_instance_texture_parameter_value(instance, "BaseColorTexture"):
        raise RuntimeError(f"{label} lost its color texture.")
    normal = textures.get("mtoon_tex_BumpMap") or textures.get("mtoon_tex_Normal") or textures.get("gltf_tex_normal")
    if normal and normal.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_NORMALMAP:
        scale = scalars.get("mtoon_BumpScale", scalars.get("mtoon_NormalScale", 1.0))
        if (LIB.get_material_instance_texture_parameter_value(instance, "NormalTexture") != normal or
                abs(LIB.get_material_instance_scalar_parameter_value(instance, "NormalStrength") - scale) > 1e-5):
            raise RuntimeError(f"{label} lost its normal map or strength.")
    cap = textures.get("mtoon_tex_SphereAdd") or textures.get("mtoon_tex_MatCap")
    if cap and cap.get_editor_property("srgb"):
        if (LIB.get_material_instance_texture_parameter_value(instance, "MatCapTexture") != cap or
                LIB.get_material_instance_scalar_parameter_value(instance, "MatCapStrength") != 1.0):
            raise RuntimeError(f"{label} lost its MatCap.")
    width = textures.get("mtoon_tex_OutlineWidthTexture") or textures.get("mtoon_tex_OutlineWidthMultiply")
    if outline and width and width.get_editor_property("srgb"):
        if LIB.get_material_instance_texture_parameter_value(outline, "OutlineWidthTexture") != width:
            raise RuntimeError(f"{label} lost its outline width mask.")
    parent = instance.get_base_material().get_name()
    if parent in ("M_MinToon_Iris", "M_MinToon_IrisTranslucent"):
        field = LIB.get_material_instance_texture_parameter_value(instance, "IrisCoordinates")
        if (outline or not field or field.get_editor_property("srgb") or
                not field.get_name().startswith("T_Iris_") or
                LIB.get_material_instance_scalar_parameter_value(instance, "IrisDefinition") != 1.0):
            raise RuntimeError(f"{label} has no usable iris coordinates or an extra outline.")
        return None
    if parent != "M_MinToon_Face":
        return None
    strength = LIB.get_material_instance_scalar_parameter_value(instance, "FaceShadowStrength")
    # Eye whites and brows can share the face texture through a rim input.
    if any(detail in slot.lower() for detail in ("eye", "brow", "mouth", "lash", "teeth", "tongue", "calvarium")):
        if outline or strength != 0 or LIB.get_material_instance_scalar_parameter_value(instance, "UseSourceFaceSDF") != 0:
            raise RuntimeError(f"{label} incorrectly uses a skin mask or outline on {slot}.")
        return None
    for key in ("mtoon_tex_UvAnimMaskTexture", "mtoon_tex_UvAnimationMask", "mtoon_tex_RimTexture", "mtoon_tex_RimMultiply"):
        field = textures.get(key)
        if not field or not field.get_editor_property("srgb"):
            continue
        name = field.get_name().lower().replace("_", "")
        if "facesdf" in name or "sdfface" in name:
            if (strength <= 0 or LIB.get_material_instance_texture_parameter_value(instance, "SourceFaceSDF") != field or
                    LIB.get_material_instance_scalar_parameter_value(instance, "UseSourceFaceSDF") != 1.0):
                raise RuntimeError(f"{label} lost the imported face mask.")
            return field
    if strength <= 0:
        return None
    field = LIB.get_material_instance_texture_parameter_value(instance, "FaceSDF")
    if (LIB.get_material_instance_scalar_parameter_value(instance, "UseSourceFaceSDF") != 0.0 or
            not field or field.get_editor_property("srgb") or field.get_name() == "T_MinToon_FaceSDF"):
        raise RuntimeError(f"{label} has no baked face mask.")
    return field


def _character(actors, mesh, label, x):
    character = _spawn(actors, unreal.SkeletalMeshActor, label, (x, 0, 0))
    comp = character.skeletal_mesh_component
    comp.set_skeletal_mesh_asset(mesh)
    source = [comp.get_material(i) for i in range(comp.get_num_materials())]
    stylize_actor(character, STYLE_ROOT)
    outlines = comp.get_editor_property("material_slots_overlay_material")
    slots = comp.get_material_slot_names()
    masks = transparent = 0
    for i, original in enumerate(source):
        instance = comp.get_material(i)
        if original and original.get_blend_mode() == unreal.BlendMode.BLEND_TRANSLUCENT:
            if instance.get_blend_mode() != unreal.BlendMode.BLEND_TRANSLUCENT or (i < len(outlines) and outlines[i]):
                raise RuntimeError(f"{label} slot {i} lost transparency or has an opaque outline.")
            transparent += 1
        if isinstance(original, unreal.MaterialInstanceConstant):
            slot = str(slots[i]) if i < len(slots) else str(i)
            field = _verify_surface(original, instance, f"{label} slot {i}", slot, outlines[i] if i < len(outlines) else None)
            if field:
                unreal.log(f"MinToon: {label} slot {i} face mask={field.get_name()}.")
                masks += 1
    unreal.log(f"MinToon: {label} slots={len(source)}, translucent={transparent}, face maps={masks}.")
    return character


def _portrait(actors, label, character):
    comp = character.skeletal_mesh_component
    head = next((comp.get_bone_name(i) for i in range(comp.get_num_bones())
                 if str(comp.get_bone_name(i)).lower().endswith("head")), None)
    if head is None:
        return
    target = comp.get_socket_location(head) + unreal.Vector(0, 0, 7)
    position = target + unreal.Vector(0, 90, 0)
    camera = _spawn(actors, unreal.CameraActor, label, (position.x, position.y, position.z),
                    unreal.MathLibrary.find_look_at_rotation(position, target))
    camera.camera_component.set_field_of_view(40)


def create_vrm_scene(vrm_path: str, second_path: str = ""):
    check_renderer()
    if not os.path.isfile(vrm_path):
        raise FileNotFoundError(f"VRM file not found: {vrm_path}")
    if second_path and not os.path.isfile(second_path):
        raise FileNotFoundError(f"Second VRM not found: {second_path}")
    if not hasattr(unreal, "VrmImporterBPFunctionLibrary"):
        raise RuntimeError("VRM4U is not loaded. Install it in Tests/Project/Plugins and restart.")
    if unreal.EditorAssetLibrary.does_directory_exist(ROOT):
        raise FileExistsError(f"{ROOT} already exists. Nothing was changed.")
    loading = unreal.EditorLoadingAndSavingUtils
    if loading.get_dirty_map_packages() or loading.get_dirty_content_packages():
        raise RuntimeError("Save or discard unsaved map/content changes first.")

    world = loading.new_blank_map(save_existing_map=True)
    if world is None:
        raise RuntimeError("New map creation was cancelled or failed.")

    mesh = _import_model(vrm_path, ROOT + "/Model")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    # The motion map inherits this start. Keep the default pawn away from the character.
    _spawn(actors, unreal.PlayerStart, "Player Start", (0, 3500, 100))
    character = _character(actors, mesh, "VRM Character", 0)
    _portrait(actors, "Camera Portrait", character)
    if second_path:
        second = _import_model(second_path, ROOT + "/SecondModel")
        other = _character(actors, second, "Second VRM", -210)
        _portrait(actors, "Camera Second Portrait", other)

    for label, shape, location, scale, tint in SET_PIECES:
        actor = _spawn(actors, unreal.StaticMeshActor, label, location)
        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        if not component.set_static_mesh(unreal.load_asset(f"/Engine/BasicShapes/{shape}")):
            raise RuntimeError(f"Could not assign /Engine/BasicShapes/{shape} to {label}.")
        actor.set_actor_scale3d(unreal.Vector(*scale))
        for instance in stylize_actor(actor, STYLE_ROOT, outline=label not in ("Ground", "Path")):
            if instance.get_name().endswith("_Outline"):
                continue
            LIB.set_material_instance_vector_parameter_value(instance, "BaseColor", unreal.LinearColor(*tint, 1.0))
            LIB.update_material_instance(instance)
            unreal.EditorAssetLibrary.save_loaded_asset(instance, only_if_is_dirty=False)

    apply_lighting_preset()
    target = unreal.Vector(0, 0, 95)
    for label, location in CAMERAS:
        position = unreal.Vector(*location)
        camera = _spawn(actors, unreal.CameraActor, label, location,
                        unreal.MathLibrary.find_look_at_rotation(position, target))
        camera.camera_component.set_field_of_view(40.0)
        if label == "Camera Wide":
            camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)

    if not loading.save_map(world, MAP_PATH):
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log(f"MinToon: created {MAP_PATH}. Review it visually; scene creation alone is not validation.")
    return world


if __name__ == "__main__":
    create_vrm_scene(os.environ.get("MINTOON_VRM", ""), os.environ.get("MINTOON_SECOND_VRM", ""))
