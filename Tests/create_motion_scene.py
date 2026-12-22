"""Build an animated Level Sequence on top of the VRM scene for motion review in UE 5.9.

Needs /Game/MinToonVRM (Tests/create_vrm_scene.py) and the engine's template mannequin copied to
/Game/Characters/Mannequins (from Engine Templates/TemplateResources/High/Characters/Content).
Retargets template animations to the VRM through its humanoid bone table, then keys a sun sweep and
an orbiting, dollying camera so shading and outlines change every frame. Writes a Movie Render
Queue config for command-line rendering (see README). Content goes to /Game/MinToonMotion.
This builds material for visual review; it is not a test result on its own.
"""
import math

import unreal


ROOT = "/Game/MinToonMotion"
VRM_MAP = "/Game/MinToonVRM/L_MinToonVRM"
MAP_PATH = ROOT + "/L_MinToonMotion"
SEQUENCE = "LS_MinToonMotion"
RENDER_CONFIG = "MRQ_MinToonMotion"
MANNEQUIN = "/Game/Characters/Mannequins"
FPS = 24
# (animation, seconds) played back to back on the character.
CLIPS = (("Anims/Unarmed/MM_Idle", 2.0), ("Anims/Unarmed/Attack/MM_Attack_01", 2.0),
         ("Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd", 4.0))
TARGET = unreal.Vector(0, 0, 130)
# Facial expression curves (VRoid morph target names, seconds -> weight) added to each clip so the
# render also covers blinking, open mouths and full-face expressions. Missing morphs are skipped.
EXPRESSIONS = {
    "MM_Idle": {"Fcl_EYE_Close": ((0, 0), (0.5, 0), (0.6, 1), (0.7, 0), (1.5, 0), (1.6, 1), (1.7, 0))},
    "MM_Attack_01": {"Fcl_ALL_Angry": ((0, 0), (0.4, 1), (1.6, 1), (2.0, 0))},
    "MF_Unarmed_Jog_Fwd": {"Fcl_ALL_Joy": ((0, 0), (0.5, 1), (4.0, 1)),
                           "Fcl_MTH_A": ((0, 0), (1.0, 0), (1.3, 1), (1.8, 0.2), (2.3, 1), (2.8, 0), (4.0, 0))},
}

tools = unreal.AssetToolsHelpers.get_asset_tools()


def _create(name, path, cls, factory):
    asset = tools.create_asset(name, path, cls, factory)
    if asset is None:
        raise RuntimeError(f"Could not create {path}/{name}.")
    return asset


def _humanoid_bones(mesh):
    """VRM humanoid name -> bone name, from the meta object VRM4U stores beside the mesh."""
    folder = mesh.get_path_name().rsplit("/", 1)[0]
    meta = next((data.get_asset() for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(folder)
                 if str(data.asset_class_path.asset_name) == "VrmMetaObject"), None)
    if meta is None:
        raise RuntimeError(f"No VRM4U meta object beside {mesh.get_path_name()}.")
    return {str(key): str(bone) for key, bone in meta.get_editor_property("humanoid_bone_table").items() if str(bone)}


def _vrm_chains(mesh):
    """Retarget root and chains, named like the mannequin's.

    The engine's skeleton templates find only the arms, head and feet of a VRM, which leaves the
    hips, spine and legs in the reference pose.
    """
    bones = _humanoid_bones(mesh)
    chains = [("Spine", "spine", "upperChest" if "upperChest" in bones else "chest"),
              ("Neck", "neck", "neck"), ("Head", "head", "head")]
    for side in ("Left", "Right"):
        key = side.lower()
        chains += [(side + "Clavicle", key + "Shoulder", key + "Shoulder"), (side + "Arm", key + "UpperArm", key + "Hand"),
                   (side + "Leg", key + "UpperLeg", key + "Foot"), (side + "Foot", key + "Toes", key + "Toes")]
        for chain, finger in (("Thumb", "Thumb"), ("Index", "Index"), ("Middle", "Middle"), ("Ring", "Ring"), ("Pinky", "Little")):
            chains.append((side + chain, f"{key}{finger}Proximal", f"{key}{finger}Distal"))
    return bones["hips"], [(name, bones[a], bones[b]) for name, a, b in chains if a in bones and b in bones]


def _vrm_rig(name, mesh):
    rig = _create(name, ROOT + "/Retarget", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    controller = unreal.IKRigController.get_controller(rig)
    controller.set_skeletal_mesh(mesh)
    root, chains = _vrm_chains(mesh)
    if not controller.set_retarget_root(root):
        raise RuntimeError(f"Could not use {root} as the retarget root.")
    for chain, start, end in chains:
        controller.add_retarget_chain(chain, start, end, "")
    return rig


def _ik_rig(name, mesh):
    rig = _create(name, ROOT + "/Retarget", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    controller = unreal.IKRigController.get_controller(rig)
    controller.set_skeletal_mesh(mesh)
    if not controller.apply_auto_generated_retarget_definition():
        raise RuntimeError(f"IK Rig could not recognise the skeleton of {mesh.get_path_name()}.")
    controller.apply_auto_fbik()
    return rig


def _retarget(source_mesh, target_mesh):
    retargeter = _create("RTG_Mannequin_To_VRM", ROOT + "/Retarget", unreal.IKRetargeter, unreal.IKRetargetFactory())
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, _ik_rig("IK_Mannequin", source_mesh))
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, _vrm_rig("IK_VRM", target_mesh))
    controller.add_default_ops()
    controller.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, controller.get_ik_rig(unreal.RetargetSourceOrTarget.SOURCE))
    controller.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, controller.get_ik_rig(unreal.RetargetSourceOrTarget.TARGET))
    controller.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    # The VRM rests in T-pose and the mannequin in A-pose; align the target's limbs to the source.
    # Both torsos rest upright. Matching the mannequin's curved spine would bend the VRM forward.
    torso = ("hips", "spine", "chest", "upperChest", "neck", "head", "leftEye", "rightEye", "jaw")
    limbs = [bone for key, bone in _humanoid_bones(target_mesh).items() if key not in torso]
    controller.auto_align_bones(limbs, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN, unreal.RetargetSourceOrTarget.TARGET)
    unreal.EditorAssetLibrary.save_loaded_asset(retargeter, only_if_is_dirty=False)

    sources = [unreal.EditorAssetLibrary.find_asset_data(f"{MANNEQUIN}/{path}") for path, _ in CLIPS]
    if not all(data.is_valid() for data in sources):
        raise RuntimeError(f"Template mannequin animations are missing under {MANNEQUIN}.")
    inputs = unreal.IKRetargetBatchOperationInputs()
    for name, value in (("assets_to_retarget", sources), ("source_mesh", source_mesh), ("target_mesh", target_mesh),
                        ("ik_retarget_asset", retargeter), ("prefix", "VRM_"), ("target_path", ROOT + "/Anims"),
                        ("include_referenced_assets", False), ("overwrite_existing_files", True)):
        inputs.set_editor_property(name, value)
    created = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    anims = {}
    for data in created:
        asset = data.get_asset()
        if isinstance(asset, unreal.AnimSequence):
            anims[str(data.asset_name)] = asset
            unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    morphs = {str(name) for name in target_mesh.get_all_morph_target_names()}
    skeleton = target_mesh.get_editor_property("skeleton")
    # An animation curve only drives a morph target when the skeleton's curve metadata says so.
    for curve in {name for keys in EXPRESSIONS.values() for name in keys} & morphs:
        skeleton.add_curve_meta_data(curve)
        skeleton.set_curve_meta_data_morph_target(curve, True)
    unreal.EditorAssetLibrary.save_loaded_asset(skeleton, only_if_is_dirty=False)
    ordered = []
    for path, seconds in CLIPS:
        clip = path.rsplit("/", 1)[-1]
        name = "VRM_" + clip
        if name not in anims:
            raise RuntimeError(f"Retargeting did not produce {name}; got {sorted(anims)}.")
        for curve, keys in EXPRESSIONS.get(clip, {}).items():
            if curve not in morphs:
                unreal.log_warning(f"MinToon: {target_mesh.get_name()} has no morph target {curve}; skipped.")
                continue
            unreal.AnimationLibrary.add_curve(anims[name], curve, unreal.RawCurveTrackTypes.RCT_FLOAT, False)
            unreal.AnimationLibrary.add_float_curve_keys(anims[name], curve, [t for t, _ in keys], [v for _, v in keys])
        unreal.EditorAssetLibrary.save_loaded_asset(anims[name], only_if_is_dirty=False)
        ordered.append((anims[name], seconds))
    return ordered


def _key_transform(binding, keys):
    """keys: (frame, location, rotation) with rotation unwrapped so yaw interpolates the short way."""
    section = binding.add_track(unreal.MovieScene3DTransformTrack).add_section()
    section.set_range(0, keys[-1][0] + 1)
    channels = section.get_all_channels()
    for frame, location, rotation in keys:
        values = location.x, location.y, location.z, rotation.roll, rotation.pitch, rotation.yaw
        for channel, value in zip(channels[:6], values):
            channel.add_key(unreal.FrameNumber(frame), value)


def create_motion_scene():
    if unreal.EditorAssetLibrary.does_directory_exist(ROOT):
        raise FileExistsError(f"{ROOT} already exists. Nothing was changed.")
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(VRM_MAP):
        raise RuntimeError(f"Could not open {VRM_MAP}; run Tests/create_vrm_scene.py first.")
    # Copy the map first and bind in the copy: sequence bindings store the map's package path,
    # so binding in the VRM map and then saving it under a new name leaves them unresolved.
    editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not unreal.EditorLoadingAndSavingUtils.save_map(editor_world, MAP_PATH) or not levels.load_level(MAP_PATH):
        raise RuntimeError(f"Could not copy {VRM_MAP} to {MAP_PATH}.")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level = actors.get_all_level_actors()
    character = next((a for a in level if a.get_actor_label() == "VRM Character"), None)
    sun = next((a for a in level if isinstance(a, unreal.DirectionalLight)), None)
    if character is None or sun is None:
        raise RuntimeError(f"{VRM_MAP} needs the VRM Character and a directional light.")
    # Only the primary character has motion tracks. Leave the comparison model in the stills map.
    for actor in level:
        if actor.get_actor_label() == "Second VRM":
            actor.set_actor_hidden_in_game(True)

    target_mesh = character.skeletal_mesh_component.get_skeletal_mesh_asset()
    source_mesh = unreal.load_asset(f"{MANNEQUIN}/Meshes/SKM_Manny_Simple")
    if source_mesh is None:
        raise RuntimeError(f"Copy the template mannequin to {MANNEQUIN} first.")
    clips = _retarget(source_mesh, target_mesh)
    total = sum(round(seconds * FPS) for _, seconds in clips)

    sequence = _create(SEQUENCE, ROOT, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
    sequence.set_display_rate(unreal.FrameRate(FPS, 1))
    sequence.set_tick_resolution(unreal.FrameRate(FPS, 1))
    sequence.set_playback_start(0)
    sequence.set_playback_end(total)

    character_binding = sequence.add_possessable(character)
    anim_track = character_binding.add_track(unreal.MovieSceneSkeletalAnimationTrack)
    start = 0
    for anim, seconds in clips:
        frames = round(seconds * FPS)
        section = anim_track.add_section()
        section.set_range(start, start + frames)
        params = section.get_editor_property("params")
        params.set_editor_property("animation", anim)
        section.set_editor_property("params", params)
        start += frames

    # Sun sweeps 150 degrees of yaw at a fixed height so the terminator crosses face and body.
    sun_start = sun.get_actor_rotation()
    _key_transform(sequence.add_possessable(sun), [
        (0, sun.get_actor_location(), unreal.Rotator(roll=sun_start.roll, pitch=-35, yaw=-120)),
        (total, sun.get_actor_location(), unreal.Rotator(roll=sun_start.roll, pitch=-35, yaw=30)),
    ])

    # Camera orbits half way round while dollying from a wide shot to a close-up.
    camera = actors.spawn_actor_from_class(unreal.CineCameraActor, unreal.Vector(900, 0, 300))
    camera.set_actor_label("Motion Camera")
    camera.get_cine_camera_component().set_editor_property("current_focal_length", 35.0)
    focus = camera.get_cine_camera_component().get_editor_property("focus_settings")
    focus.set_editor_property("focus_method", unreal.CameraFocusMethod.DISABLE)
    camera.get_cine_camera_component().set_editor_property("focus_settings", focus)
    keys, previous_yaw = [], None
    for step in range(9):
        t = step / 8
        angle = 20.0 + (160.0 - 20.0) * t
        radius = 950.0 + (380.0 - 950.0) * t
        height = 320.0 + (160.0 - 320.0) * t
        location = unreal.Vector(radius * math.cos(math.radians(angle)), radius * math.sin(math.radians(angle)), height)
        rotation = unreal.MathLibrary.find_look_at_rotation(location, TARGET)
        if previous_yaw is not None:
            while rotation.yaw - previous_yaw > 180:
                rotation.yaw -= 360
            while rotation.yaw - previous_yaw < -180:
                rotation.yaw += 360
        previous_yaw = rotation.yaw
        keys.append((round(t * total), location, rotation))
    camera_binding = sequence.add_possessable(camera)
    _key_transform(camera_binding, keys)
    cut = sequence.add_track(unreal.MovieSceneCameraCutTrack).add_section()
    cut.set_range(0, total)
    cut.set_camera_binding_id(sequence.get_binding_id(camera_binding))
    unreal.EditorAssetLibrary.save_loaded_asset(sequence, only_if_is_dirty=False)

    # Loop the sequence when the map runs as a game (packaged check); MRQ drives its own player.
    player = actors.spawn_actor_from_class(unreal.LevelSequenceActor, unreal.Vector(0, 0, 0))
    player.set_actor_label("Motion Sequence")
    player.set_sequence(sequence)
    playback = player.get_editor_property("playback_settings")
    playback.set_editor_property("auto_play", True)
    playback.set_editor_property("loop_count", unreal.MovieSceneSequenceLoopCount(value=-1))
    player.set_editor_property("playback_settings", playback)

    _render_config()
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log(f"MinToon: created {MAP_PATH} with {ROOT}/{SEQUENCE} ({total} frames at {FPS} fps).")


def _render_config():
    config = _create(RENDER_CONFIG, ROOT, unreal.MoviePipelinePrimaryConfig, None)
    output = config.find_or_add_setting_by_class(unreal.MoviePipelineOutputSetting)
    output.set_editor_property("output_resolution", unreal.IntPoint(1280, 720))
    output.set_editor_property("file_name_format", "MinToonMotion.{frame_number}")
    output.set_editor_property("output_directory", unreal.DirectoryPath("{project_dir}/Saved/MinToonMotion"))
    config.find_or_add_setting_by_class(unreal.MoviePipelineDeferredPassBase)
    config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_PNG)
    # Real-time sky light capture needs rendered frames before its first update; warm up first.
    aa = config.find_or_add_setting_by_class(unreal.MoviePipelineAntiAliasingSetting)
    aa.set_editor_property("engine_warm_up_count", 64)
    aa.set_editor_property("render_warm_up_count", 32)
    # Motion blur smears outlines and hides frame-to-frame flicker this render is meant to show.
    cvars = config.find_or_add_setting_by_class(unreal.MoviePipelineConsoleVariableSetting)
    cvars.add_or_update_console_variable("r.MotionBlurQuality", 0)
    unreal.EditorAssetLibrary.save_loaded_asset(config, only_if_is_dirty=False)


if __name__ == "__main__":
    create_motion_scene()
