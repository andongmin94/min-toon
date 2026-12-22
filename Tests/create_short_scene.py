"""Build a 12 second, four-shot Level Sequence with the imported VRM in UE 5.9.

A walk down a tree-lined path, a tracking profile, a stop, then a look and a smile to camera.
Needs /Game/MinToonVRM (Tests/create_vrm_scene.py) and the template mannequin that
Tests/create_motion_scene.py uses. Content goes to /Game/MinToonShort; frames are rendered with
MRQ_MinToonShort to Saved/MinToonShort. This is material for visual review, not a test result.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import create_motion_scene as motion  # noqa: E402
from mintoon import apply_lighting_preset, check_renderer, stylize_actor  # noqa: E402

ROOT = "/Game/MinToonShort"
LOOK = ROOT + "/Look"
MAP_PATH = ROOT + "/L_MinToonShort"
SEQUENCE = "LS_MinToonShort"
MODEL = "/Game/MinToonVRM/Model"
FPS = 24
WALK, IDLE = "MF_Unarmed_Walk_Fwd", "MM_Idle"
WALK_RATE = 0.5
# Shot boundaries in frames. The character slows down over the first frames of the third shot.
SHOTS = (0, 84, 144, 204, 288)
STOP = 164
LOOK_AT = (2.6, 3.5)  # Seconds into the idle section over which the head turns to camera.
HEAD_YAW = 26.0

LIB = unreal.MaterialEditingLibrary
V = unreal.Vector


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _piece(label, shape, tint, outline=True):
    """One stylized prototype per colour; copies share its material instances."""
    actor = _actors().spawn_actor_from_class(unreal.StaticMeshActor, V())
    actor.set_actor_label(label)
    actor.static_mesh_component.set_static_mesh(unreal.load_asset(f"/Engine/BasicShapes/{shape}"))
    for instance in stylize_actor(actor, LOOK, outline=outline):
        if not instance.get_name().endswith("_Outline"):
            LIB.set_material_instance_vector_parameter_value(instance, "BaseColor", unreal.LinearColor(*tint, 1.0))
            LIB.update_material_instance(instance)
            unreal.EditorAssetLibrary.save_loaded_asset(instance, only_if_is_dirty=False)
    return actor


def _place(actor, location, scale, yaw=0.0):
    actor.set_actor_location_and_rotation(V(*location), unreal.Rotator(yaw=yaw), False, False)
    actor.set_actor_scale3d(V(*scale))


def _scatter(prototype, placements):
    """Move the prototype to the first placement and duplicate it for the rest."""
    for index, (location, scale) in enumerate(placements):
        actor = prototype if index == 0 else _actors().duplicate_actor(prototype)
        if index:
            actor.set_actor_label(f"{prototype.get_actor_label()} {index + 1}")
        _place(actor, location, scale, yaw=index * 47.0)


def _build_set():
    ground = _piece("Ground", "Cube", (0.33, 0.56, 0.27), outline=False)
    _place(ground, (0, 0, -13), (240, 240, 0.2))
    path = _piece("Path", "Cube", (0.76, 0.66, 0.50))
    _place(path, (0, 0, -10), (240, 2.6, 0.2))

    trunks, leaves, light_leaves = [], [], []
    for index in range(9):
        x = -2300 + index * 420
        for side in (-1, 1):
            if side > 0 and x > -300:
                continue  # Keep the camera side open: no trunks in frame, no shade on the last shots.
            shift = 60 * math.sin(index * 2.1 + side)
            size = 1.0 + 0.16 * math.sin(index * 1.7 + side * 2)
            px, py = x + shift, side * (330 + 35 * math.cos(index * 1.3))
            trunks.append(((px, py, 120 * size), (0.32, 0.32, 2.6 * size)))
            leaves.append(((px, py, 330 * size), (2.9 * size, 2.9 * size, 2.3 * size)))
            light_leaves.append(((px + 50, py - side * 45, 415 * size), (2.0 * size, 2.0 * size, 1.6 * size)))
    _scatter(_piece("Trunk", "Cylinder", (0.38, 0.24, 0.16)), trunks)
    _scatter(_piece("Leaves", "Sphere", (0.16, 0.44, 0.24)), leaves)
    _scatter(_piece("Leaves Light", "Sphere", (0.30, 0.60, 0.28)), light_leaves)
    _scatter(_piece("Bush", "Sphere", (0.22, 0.50, 0.25)), [
        ((-2100 + i * 390, side * (205 + 18 * math.sin(i)), 8), (0.9, 0.8, 0.62))
        for i in range(10) for side in (-1, 1)])
    _scatter(_piece("Hill", "Sphere", (0.36, 0.58, 0.42), outline=False), [
        ((-9500, -4200, -300), (70, 70, 22)), ((-10200, 1200, -300), (90, 80, 28)),
        ((-8800, 6200, -300), (65, 70, 20)), ((-3000, -10200, -300), (90, 60, 24)),
        ((4200, -10600, -300), (80, 60, 20))])
    _scatter(_piece("Cloud", "Sphere", (0.95, 0.96, 1.0), outline=False), [
        ((-9000, -2600, 2900), (15, 24, 5)), ((-9000, -1300, 3150), (13, 18, 6)),
        ((-9500, 3600, 3400), (15, 28, 5)), ((-9500, 4900, 3200), (12, 17, 4)),
        ((-1500, -9000, 2500), (26, 14, 5)), ((-300, -9000, 2750), (18, 12, 6))])
    for actor in _actors().get_all_level_actors():
        label = actor.get_actor_label()
        if not label.startswith(("Cloud", "Leaves", "Bush")):
            continue
        if not label.startswith("Cloud"):
            # Self-shadowing draws the low-poly facets as a ragged terminator. Let a smaller
            # hidden copy cast the shadow on everything else.
            caster = _actors().duplicate_actor(actor)
            caster.set_actor_label("Shadow " + label)
            caster.set_actor_scale3d(actor.get_actor_scale3d() * 0.9)
            caster.set_actor_hidden_in_game(True)
            caster.static_mesh_component.set_editor_property("cast_hidden_shadow", True)
        actor.static_mesh_component.set_cast_shadow(False)


def _pose(anim, time):
    options = unreal.AnimPoseEvaluationOptions()
    return unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, time, options)


def _bone(pose, name, space=unreal.AnimPoseSpaces.WORLD):
    return unreal.AnimPoseExtensions.get_bone_pose(pose, name, space)


def _ground_speed(anim):
    """Median speed (cm/s at normal rate) at which the hips pass over a planted foot."""
    steps = 60
    step = anim.get_play_length() / steps
    speeds = []
    for foot in ("Foot_L", "Foot_R"):
        poses = [_pose(anim, i * step) for i in range(steps + 1)]
        points = [(_bone(p, foot).translation.y - _bone(p, "Hips").translation.y, _bone(p, foot).translation.z) for p in poses]
        floor = min(z for _, z in points)
        speeds += [(a[0] - b[0]) / step for a, b in zip(points, points[1:]) if max(a[1], b[1]) < floor + 1.5]
    speeds.sort()
    if not speeds or speeds[len(speeds) // 2] < 30:
        raise RuntimeError(f"No planted foot found in {anim.get_name()}: {speeds[:5]}.")
    return speeds[len(speeds) // 2]


def _aim_head(anim, turn_to_camera):
    """Level the face, then optionally ease in a neck and head turn over LOOK_AT.

    The mannequin clips look at the ground a few metres ahead. The lift is one constant angle, so
    the clip's own head movement stays.
    """
    count = anim.get_editor_property("number_of_sampled_keys")
    length = anim.get_play_length()
    keys = {"Neck": ([], [], []), "Head": ([], [], [])}
    names = [str(n).lower() for n in unreal.AnimationLibrary.get_animation_track_names(anim)]
    for bone in keys:
        if bone.lower() not in names:
            raise RuntimeError(f"{anim.get_name()} has no {bone} track; got {names[:12]}.")
    rest = unreal.AnimPoseExtensions.get_ref_bone_pose(_pose(anim, 0), "Head", unreal.AnimPoseSpaces.WORLD).rotation

    def drop(time):
        forward = (_bone(_pose(anim, time), "Head").rotation * rest.inversed()).rotate_vector(V(0, 1, 0))
        return -math.degrees(math.asin(max(-1.0, min(1.0, forward.z))))

    lift = sum(drop(length * i / 12) for i in range(13)) / 13 - 2.0
    unreal.log(f"MinToon: raising the head in {anim.get_name()} by {lift:.1f} degrees.")
    for index in range(count):
        time = length * index / (count - 1)
        t = min(1.0, max(0.0, (time - LOOK_AT[0]) / (LOOK_AT[1] - LOOK_AT[0])))
        yaw = HEAD_YAW * t * t * (3 - 2 * t) if turn_to_camera else 0.0
        pose = _pose(anim, time)
        neck, head = _bone(pose, "Neck"), _bone(pose, "Head")
        local = {b: _bone(pose, b, unreal.AnimPoseSpaces.LOCAL) for b in keys}
        for bone, world, share in (("Neck", neck, 0.35), ("Head", head, 0.65)):
            # world = parent * local, so a turn T about a world axis becomes
            # local * world^-1 * T * world.
            half = math.radians(lift * share) / 2
            turn = unreal.Rotator(yaw=yaw * share).quaternion() * unreal.Quat(math.sin(half), 0, 0, math.cos(half))
            q = world.rotation
            rotation = local[bone].rotation * (q.inversed() * turn * q)
            positions, rotations, scales = keys[bone]
            positions.append(local[bone].translation)
            rotations.append(rotation.normalized())
            scales.append(V(1, 1, 1))
    controller = anim.get_editor_property("controller")
    controller.open_bracket("MinToon head aim", False)
    for bone, (positions, rotations, scales) in keys.items():
        controller.set_bone_track_keys(bone, positions, rotations, scales, False)
    controller.close_bracket(False)


def _transform(binding, keys, linear=False):
    """keys: (frame, location, (roll, pitch, yaw))."""
    section = binding.add_track(unreal.MovieScene3DTransformTrack).add_section()
    section.set_range(0, SHOTS[-1] + 1)
    mode = unreal.MovieSceneKeyInterpolation.LINEAR if linear else unreal.MovieSceneKeyInterpolation.AUTO
    for frame, location, rotation in keys:
        for channel, value in zip(section.get_all_channels()[:6], (location.x, location.y, location.z, *rotation)):
            channel.add_key(unreal.FrameNumber(frame), value, 0.0, unreal.MovieSceneTimeUnit.DISPLAY_RATE, mode)


def _animate(binding, clips):
    """clips: (animation, start, end, rate, first frame of a cross-fade in, last frame of it)."""
    track = binding.add_track(unreal.MovieSceneSkeletalAnimationTrack)
    for row, (anim, start, end, rate, fade) in enumerate(clips):
        section = track.add_section()
        section.set_range(start, end)
        section.set_row_index(row)
        params = section.get_editor_property("params")
        params.set_editor_property("animation", anim)
        play_rate = unreal.MovieSceneTimeWarpVariant()
        play_rate.set_fixed_play_rate(rate)
        params.set_editor_property("play_rate", play_rate)
        section.set_editor_property("params", params)
        weight = section.get_all_channels()[0]
        for frame, value in fade:
            weight.add_key(unreal.FrameNumber(frame), value)


def _render_config():
    config = motion._create("MRQ_MinToonShort", ROOT, unreal.MoviePipelinePrimaryConfig, None)
    output = config.find_or_add_setting_by_class(unreal.MoviePipelineOutputSetting)
    output.set_editor_property("output_resolution", unreal.IntPoint(1920, 1080))
    output.set_editor_property("file_name_format", "MinToonShort.{frame_number}")
    output.set_editor_property("output_directory", unreal.DirectoryPath("{project_dir}/Saved/MinToonShort"))
    config.find_or_add_setting_by_class(unreal.MoviePipelineDeferredPassBase)
    config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_PNG)
    # Warm-up runs for every shot, so the sky light and temporal history settle after each cut.
    aa = config.find_or_add_setting_by_class(unreal.MoviePipelineAntiAliasingSetting)
    aa.set_editor_property("engine_warm_up_count", 64)
    aa.set_editor_property("render_warm_up_count", 32)
    cvars = config.find_or_add_setting_by_class(unreal.MoviePipelineConsoleVariableSetting)
    cvars.add_or_update_console_variable("r.MotionBlurQuality", 0)
    unreal.EditorAssetLibrary.save_loaded_asset(config, only_if_is_dirty=False)


def create_short_scene():
    check_renderer()
    if unreal.EditorAssetLibrary.does_directory_exist(ROOT):
        raise FileExistsError(f"{ROOT} already exists. Nothing was changed.")
    mesh = next((data.get_asset() for data in unreal.AssetRegistryHelpers.get_asset_registry()
                 .get_assets_by_path(MODEL) if data.asset_class_path.asset_name == "SkeletalMesh"), None)
    mannequin = unreal.load_asset(f"{motion.MANNEQUIN}/Meshes/SKM_Manny_Simple")
    if mesh is None or mannequin is None:
        raise RuntimeError(f"Import the VRM to {MODEL} and copy the mannequin to {motion.MANNEQUIN} first.")

    loading = unreal.EditorLoadingAndSavingUtils
    world = loading.new_blank_map(save_existing_map=False)
    if not loading.save_map(world, MAP_PATH):
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    levels.load_level(MAP_PATH)

    _build_set()
    apply_lighting_preset()
    sun = next(a for a in _actors().get_all_level_actors() if isinstance(a, unreal.DirectionalLight))
    # The character faces +X. Light comes from the front and camera side.
    sun.set_actor_rotation(unreal.Rotator(pitch=-36, yaw=-142), False)

    character = _actors().spawn_actor_from_class(unreal.SkeletalMeshActor, V())
    character.set_actor_label("VRM Character")
    character.skeletal_mesh_component.set_skeletal_mesh_asset(mesh)
    stylize_actor(character, LOOK)

    # Reuse the review scene's retargeting with this scene's clips.
    motion.ROOT = ROOT
    motion.CLIPS = ((f"Anims/Unarmed/Walk/{WALK}", 0), (f"Anims/Unarmed/{IDLE}", 0))
    motion.EXPRESSIONS = {
        WALK: {"Fcl_EYE_Close": ((0, 0), (0.80, 0), (0.85, 1), (0.91, 0), (1.5, 0))},
        IDLE: {"Fcl_EYE_Close": ((0, 0), (0.95, 0), (1.03, 1), (1.13, 0), (3.0, 0), (3.08, 1), (3.18, 0),
                                 (5.55, 0), (5.63, 1), (5.73, 0)),
               "Fcl_ALL_Fun": ((0, 0), (3.6, 0), (4.3, 0.85), (7.5, 0.85))},
    }
    (walk, _), (idle, _) = motion._retarget(mannequin, mesh)
    for asset in unreal.EditorAssetLibrary.list_assets(ROOT + "/Retarget"):
        unreal.EditorAssetLibrary.save_asset(asset, only_if_is_dirty=False)

    # Lock the clip in place and move the actor as fast as its hips pass over a planted foot.
    speed = _ground_speed(walk) * WALK_RATE / FPS
    unreal.log(f"MinToon: the character walks at {speed * FPS:.1f} cm/s.")
    walk.set_editor_property("force_root_lock", True)
    _aim_head(walk, False)
    _aim_head(idle, True)
    for anim in (walk, idle):
        unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)

    sequence = motion._create(SEQUENCE, ROOT, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
    sequence.set_display_rate(unreal.FrameRate(FPS, 1))
    sequence.set_tick_resolution(unreal.FrameRate(FPS, 1))
    sequence.set_playback_start(0)
    sequence.set_playback_end(SHOTS[-1])

    # Constant speed, then a linear slow-down that ends at the origin.
    slow, frames = SHOTS[2], STOP - SHOTS[2]

    def character_x(frame):
        if frame >= STOP:
            return 0.0
        if frame >= slow:
            return -speed * (STOP - frame) ** 2 / (2 * frames)
        return -speed * frames / 2 - speed * (slow - frame)

    binding = sequence.add_possessable(character)
    facing = (0.0, 0.0, -90.0)
    _transform(binding, [(f, V(character_x(f), 0, 0), facing)
                         for f in [0, *range(slow, STOP + 1, 2), SHOTS[-1]]], linear=True)
    _animate(binding, [
        (walk, 0, STOP, WALK_RATE, ((slow, 1), (STOP - 1, 0))),
        (idle, slow, SHOTS[-1], 1.0, ((slow, 0), (STOP - 1, 1))),
    ])

    # (focal length, [(frame, camera position, target)]) for each shot.
    def follow(frame, offset, height):
        x = character_x(frame)
        return frame, V(x + offset[0], offset[1], offset[2]), V(x, 0, height)

    wide_x = character_x(SHOTS[1]) + 440
    shots = (
        ("Shot 1 Wide", 35, [(f, V(wide_x, 95, 88 + f * 0.25), V(character_x(f), 0, 98)) for f in range(0, 85, 12)]),
        ("Shot 2 Profile", 50, [follow(f, (95 - (f - 84) * 0.7, 245, 150), 146) for f in range(84, 145, 6)]),
        ("Shot 3 Stop", 40, [(f, V(255 - (f - 144) * 0.35, 120, 150), V(character_x(f) * 0.6, 0, 142))
                             for f in range(144, 205, 6)]),
        ("Shot 4 Close", 50, [(f, V(168 - (f - 204) * 0.30, 82 - (f - 204) * 0.146, 164), V(4, 2, 162))
                              for f in range(204, 289, 12)]),
    )
    cuts = sequence.add_track(unreal.MovieSceneCameraCutTrack)
    for index, (label, focal, keys) in enumerate(shots):
        camera = _actors().spawn_actor_from_class(unreal.CineCameraActor, keys[0][1])
        camera.set_actor_label(label)
        lens = camera.get_cine_camera_component()
        lens.set_editor_property("current_focal_length", float(focal))
        focus = lens.get_editor_property("focus_settings")
        focus.set_editor_property("focus_method", unreal.CameraFocusMethod.DISABLE)
        lens.set_editor_property("focus_settings", focus)
        transforms = []
        for frame, location, target in keys:
            look = unreal.MathLibrary.find_look_at_rotation(location, target)
            transforms.append((frame, location, (0.0, look.pitch, look.yaw % 360)))
        camera_binding = sequence.add_possessable(camera)
        _transform(camera_binding, transforms)
        cut = cuts.add_section()
        cut.set_range(SHOTS[index], SHOTS[index + 1])
        cut.set_camera_binding_id(sequence.get_binding_id(camera_binding))
    unreal.EditorAssetLibrary.save_loaded_asset(sequence, only_if_is_dirty=False)

    _render_config()
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log(f"MinToon: created {MAP_PATH} with {ROOT}/{SEQUENCE} ({SHOTS[-1]} frames at {FPS} fps).")


if __name__ == "__main__":
    create_short_scene()
