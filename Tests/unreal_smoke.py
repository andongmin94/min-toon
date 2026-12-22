"""Run via Tools > Execute Python Script in a disposable UE 5.9 project.

Creates native assets under /Game/MinToonSmoke and removes only that test folder.
This checks asset structure; creation also rejects compiler errors returned by
the current editor. It does NOT validate rendered appearance or target-platform cooking.
"""
import sys
import unittest
import unreal

from mintoon import ToonSettings, create_starter_assets, ensure_style_library, stylize_actor

ROOT = "/Game/MinToonSmoke"
# Expected diffuse breakpoint, indirect scale, outline width in pixels, pivot factor and extinction.
PARTS = {"Body": (0.42, 0.92, 1.65, 0.0, 5.0), "Face": (0.18, 1.0, 1.88, 0.0, 2.0),
         "Hair": (0.40, 1.0, 1.75, 0.0, 6.0), "Background": (0.40, 1.0, 1.85, 1.0, 4.0)}


def _cleanup_test_assets():
    # Delete the parents before their shared default mask. Force-delete nulls references.
    for suffix in ("Face", "Iris", "IrisTranslucent"):
        asset = ROOT + "/Style/M_MinToon_" + suffix
        if unreal.EditorAssetLibrary.does_asset_exist(asset) and not unreal.EditorAssetLibrary.delete_asset(asset):
            raise RuntimeError(f"Could not remove {asset}.")
    if not unreal.EditorAssetLibrary.delete_directory(ROOT):
        raise RuntimeError(f"Could not remove smoke-test assets under {ROOT}. Inspect the Output Log.")


class NativeAssetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profile, cls.material, cls.instance = create_starter_assets(ROOT, ToonSettings())

    def test_apply_undo_redo_keeps_saved_assets(self):
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        try:
            actor.set_actor_label("Smoke Undo")
            mesh = actor.get_component_by_class(unreal.StaticMeshComponent)
            mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
            original = mesh.get_material(0)
            with unreal.ScopedEditorTransaction("MinToon smoke stylize"):
                created = stylize_actor(actor, ROOT)
            self.assertEqual(len(created), 2)
            library = ensure_style_library(ROOT + "/Style")
            saved = [item.get_path_name() for item in (*library.values(), *created)]
            self.assertEqual(len(saved), 20)
            unreal.SystemLibrary.execute_console_command(actor, "TRANSACTION UNDO")
            try:
                self.assertEqual(mesh.get_material(0), original)
                self.assertFalse(any(mesh.get_editor_property("material_slots_overlay_material")))
                dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
                self.assertFalse([p.get_name() for p in dirty if p.get_name().startswith(ROOT + "/")])
                for path in saved:
                    self.assertTrue(unreal.EditorAssetLibrary.does_asset_exist(path), path)
            finally:
                unreal.SystemLibrary.execute_console_command(actor, "TRANSACTION REDO")
            self.assertEqual(mesh.get_material(0), created[0])
            self.assertEqual(mesh.get_editor_property("material_slots_overlay_material")[0], created[1])
        finally:
            actors.destroy_actor(actor)

    def test_native_types(self):
        self.assertIsInstance(self.profile, unreal.ToonProfile)
        self.assertIsInstance(self.material, unreal.Material)
        self.assertIsInstance(self.instance, unreal.MaterialInstanceConstant)
        self.assertEqual(self.instance.get_editor_property("parent"), self.material)

    def test_toon_and_parameters(self):
        nodes = unreal.MaterialEditingLibrary.get_material_expressions(self.material)
        toon_nodes = [node for node in nodes if isinstance(node, unreal.MaterialExpressionSubstrateToonBSDF)]
        self.assertEqual(len(toon_nodes), 1)
        self.assertEqual(unreal.MaterialEditingLibrary.get_material_instance_toon_profile_parameter_value(
            self.instance, "ToonProfile"), self.profile)
        self.assertEqual(set(map(str, unreal.MaterialEditingLibrary.get_scalar_parameter_names(self.material))),
                         {"Roughness", "Specular", "Anisotropy", "RimPower", "RimStrength",
                          "NormalStrength", "MatCapStrength"})
        self.assertEqual(set(map(str, unreal.MaterialEditingLibrary.get_vector_parameter_names(self.material))),
                         {"BaseColor", "RimColor", "EmissiveColor"})
        self.assertEqual(set(map(str, unreal.MaterialEditingLibrary.get_texture_parameter_names(self.material))),
                         {"BaseColorTexture", "NormalTexture", "MatCapTexture"})
        lib = unreal.MaterialEditingLibrary
        normal = lib.get_material_default_texture_parameter_value(self.material, "NormalTexture")
        self.assertEqual(normal, unreal.load_asset("/Engine/EngineMaterials/FlatNormal"))
        self.assertEqual(normal.get_editor_property("compression_settings"), unreal.TextureCompressionSettings.TC_NORMALMAP)
        self.assertEqual(lib.get_material_instance_scalar_parameter_value(self.instance, "MatCapStrength"), 0.0)

    def test_profile_values(self):
        settings = self.profile.get_editor_property("settings")
        self.assertAlmostEqual(settings.get_editor_property("diffuse_indirect_scale"), 0.35, places=5)
        self.assertAlmostEqual(settings.get_editor_property("specular_indirect_scale"), 0.2, places=5)

    def test_existing_content_is_not_overwritten(self):
        with self.assertRaises(FileExistsError):
            create_starter_assets(ROOT)
        self.assertEqual(self.instance.get_editor_property("parent"), self.material)

    def test_native_preflight(self):
        settings = unreal.MinToonSettings()
        for root in (ROOT, "/Game/../Engine", "/Engine/MinToon"):
            assets, error = unreal.MinToonLibrary.create_starter_assets(root, settings)
            self.assertTrue(error)
            self.assertFalse(assets)
        settings.roughness = 1.1
        assets, error = unreal.MinToonLibrary.create_starter_assets(ROOT + "/Invalid", settings)
        self.assertTrue(error)
        self.assertFalse(assets)

    def test_style_library_profiles_and_outline(self):
        library = ensure_style_library(ROOT + "/Style")
        for name, (breakpoint, indirect, width, pivot, extinction) in PARTS.items():
            settings = library[f"TP_{name}"].get_editor_property("settings")
            text = settings.export_text()
            # The imported ramp replaced the factory 4-step ramp (its second key is at 0.25).
            self.assertIn(f"Time={breakpoint:.6f}", text, name)
            self.assertNotIn("Time=0.260000", text.split("SpecularRamp=")[0], name)
            self.assertTrue(settings.get_editor_property("diffuse_ramp_include_shadow"), name)
            self.assertAlmostEqual(settings.get_editor_property("shadow_extinction_coefficient"), extinction)
            self.assertAlmostEqual(settings.get_editor_property("diffuse_indirect_scale"),
                                   indirect, places=5)
            for parameter, value in (("OutlineWidth", width), ("OutlineFromPivot", pivot)):
                actual = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(
                    library[f"MI_Outline_{name}"], parameter)
                self.assertAlmostEqual(actual, value, places=5, msg=f"{name} {parameter}")
        self.assertEqual(library["Outline"].get_editor_property("blend_mode"), unreal.BlendMode.BLEND_MASKED)
        outline_nodes = unreal.MaterialEditingLibrary.get_material_expressions(library["Outline"])
        self.assertTrue(any(isinstance(node, unreal.MaterialExpressionObjectBounds) for node in outline_nodes))
        for key in ("Outline", "M_Translucent", "M_Iris", "M_IrisTranslucent", "M_HairGlint",
                    *(f"M_{name}" for name in PARTS)):
            self.assertTrue(library[key].get_editor_property("used_with_morph_targets"), key)
        # Second call loads the same set instead of creating or overwriting.
        self.assertEqual(ensure_style_library(ROOT + "/Style")["M_Body"], library["M_Body"])

    def test_face_shadow_parameters_and_mask(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        face = styles["M_Face"]
        names = set(map(str, lib.get_scalar_parameter_names(face)))
        self.assertTrue({"FaceShadowStrength", "FaceShadowSoftness", "FaceYaw", "UseSourceFaceSDF",
                         "FaceTrackHead", "FaceShadowEyeNear", "FaceShadowEyeFar", "FaceShadowEyeSlot", "LipLineStrength"} <= names)
        self.assertTrue({"FaceSDF", "SourceFaceSDF"} <= set(map(str, lib.get_texture_parameter_names(face))))
        self.assertNotIn("FaceSDF", map(str, lib.get_texture_parameter_names(styles["M_Body"])))
        mask = styles["FaceSDF"]
        self.assertIsInstance(mask, unreal.Texture2D)
        self.assertEqual(lib.get_material_default_texture_parameter_value(face, "FaceSDF"), mask)
        self.assertFalse(mask.get_editor_property("srgb"))
        self.assertEqual(mask.get_editor_property("compression_settings"), unreal.TextureCompressionSettings.TC_MASKS)
        self.assertLessEqual({"OutlineMaxWidth", "OutlineUseAlpha", "OutlineTintFromTexture"},
                             set(map(str, lib.get_scalar_parameter_names(styles["Outline"]))))
        self.assertIn("OutlineWidthTexture", map(str, lib.get_texture_parameter_names(styles["Outline"])))

    def test_hair_and_iris_parameters(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        glint = styles["M_HairGlint"]
        self.assertEqual(glint.get_editor_property("blend_mode"), unreal.BlendMode.BLEND_ADDITIVE)
        for key, parameters in (
            ("M_Hair", {"HairBandStrength", "HairBandWidth", "HairBandOffset"}),
            ("M_HairGlint", {"GlintStrength"}),
            ("M_Iris", {"CatchlightStrength", "CatchlightRadius", "IrisDefinition", "IrisFill",
                        "FaceShadowStrength", "FaceShadowEyeNear", "FaceShadowEyeFar", "FaceTrackHead"}),
        ):
            self.assertLessEqual(parameters, set(map(str, lib.get_scalar_parameter_names(styles[key]))))
        for key in ("M_Iris", "M_IrisTranslucent"):
            self.assertIn("IrisCoordinates", map(str, lib.get_texture_parameter_names(styles[key])))
        self.assertEqual(styles["M_IrisTranslucent"].get_blend_mode(), unreal.BlendMode.BLEND_TRANSLUCENT)
        self.assertNotIn("HairBandStrength", map(str, lib.get_scalar_parameter_names(styles["M_Body"])))
        groups = {str(node.get_editor_property("group")) for node in lib.get_material_expressions(styles["M_Face"])
                  if isinstance(node, unreal.MaterialExpressionScalarParameter)}
        self.assertLessEqual({"Surface", "Face Shadow", "Eyes", "Lips"}, groups)

    def test_multilingual_skeletal_slots(self):
        # Use actual LOD and UV data for iris + face. Do not rename slots on an engine asset.
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        mesh = unreal.EditorAssetLibrary.duplicate_asset("/Engine/EngineMeshes/SkeletalCube", ROOT + "/SK_Test")
        self.assertIsNotNone(mesh)
        clear = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_Clear", ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(clear, styles["M_Translucent"])
        lib.set_material_instance_scalar_parameter_value(clear, "Opacity", 0.55)
        lib.update_material_instance(clear)
        glint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_BraidedHair", ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(glint, self.material)
        texture = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
        lib.set_material_instance_texture_parameter_value(glint, "BaseColorTexture", texture)
        lib.update_material_instance(glint)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
        try:
            comp = actor.skeletal_mesh_component
            for index, (name, parent, hull) in enumerate((
                ("顔", "Face", True), ("눈동자", "Iris", False), ("髮+", "HairGlint", False),
                ("白目", "Face", False), ("睫", "Face", False), ("입술", "Face", False),
                ("Eyeglasses", "Body", True), ("HairClip", "Body", True),
                ("머리카락", "Hair", True), ("服", "Body", True), ("袖口", "Body", True),
                ("HairHighlight", "Hair", True), ("髪ハイライト", "HairGlint", False),
                ("EyeIris", "IrisTranslucent", False), ("Glasses_Lens", "Translucent", False),
                ("MaterialSlot_0", "Hair", True), ("Slot0", "Hair", True), ("Material_얼굴", "Face", True),
            )):
                with self.subTest(name=name):
                    actor.set_actor_label(f"Part{index}")
                    entries = list(mesh.get_editor_property("materials"))
                    entries[0].set_editor_property("material_slot_name", unreal.Name(name))
                    entries[0].set_editor_property("material_interface", self.instance)
                    mesh.set_editor_property("materials", entries)
                    comp.set_skeletal_mesh_asset(mesh)
                    transparent = parent.endswith("Translucent")
                    source = glint if parent == "HairGlint" or name in ("MaterialSlot_0", "Slot0") else self.instance
                    comp.set_material(0, clear if transparent else source)
                    stylize_actor(actor, ROOT)
                    result = comp.get_material(0)
                    self.assertEqual(result.get_editor_property("parent"), styles["M_" + parent])
                    overlays = comp.get_editor_property("material_slots_overlay_material")
                    self.assertEqual(bool(overlays and overlays[0]), hull)
                    scalar = lib.get_material_instance_scalar_parameter_value
                    if hull:
                        limit = scalar(overlays[0], "OutlineMaxWidth")
                        self.assertAlmostEqual(limit, 0.06 if name == "Eyeglasses" else 2.0, places=5)
                    if parent == "HairGlint":
                        self.assertEqual(lib.get_material_instance_texture_parameter_value(
                            result, "BaseColorTexture"), texture)
                    if transparent:
                        self.assertAlmostEqual(scalar(result, "Opacity"), 0.55)
                    if parent == "Translucent":
                        self.assertGreater(scalar(result, "LensClarity"), 0)
                    if parent.startswith("Iris"):
                        self.assertEqual(scalar(result, "IrisDefinition"), 1)
                        self.assertEqual(scalar(result, "FaceShadowStrength"), 1)
                        coords = lib.get_material_instance_texture_parameter_value(result, "IrisCoordinates")
                        self.assertTrue(coords.get_path_name().startswith(ROOT + "/Iris/"))
                        self.assertFalse(coords.get_editor_property("srgb"))
                    if parent == "Face":
                        # The eye white follows the skin's shadow, but lashes and lips stay as painted.
                        self.assertEqual(scalar(result, "FaceShadowStrength"), int(hull or name == "白目"))
                        self.assertEqual(scalar(result, "FaceShadowEyeSlot"), int(name == "白目"))
                        self.assertEqual(scalar(result, "LipLineStrength") > 0, hull)
                    self.assertFalse(stylize_actor(actor, ROOT), name)
                    self.assertEqual(comp.get_material(0), result)
                    self.assertEqual(list(comp.get_editor_property("material_slots_overlay_material")), list(overlays))
        finally:
            actors.destroy_actor(actor)

    def test_conflict_keeps_every_actor_binding(self):
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        mesh = unreal.EditorAssetLibrary.duplicate_asset("/Engine/EngineMeshes/SkeletalCube", ROOT + "/SK_Conflict")
        entries = [unreal.SkeletalMaterial(), unreal.SkeletalMaterial()]
        for slot, name in zip(entries, ("Jacket", "Hair")):
            slot.set_editor_property("material_slot_name", unreal.Name(name))
            slot.set_editor_property("material_interface", self.instance)
        mesh.set_editor_property("materials", entries)
        actor = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
        try:
            actor.set_actor_label("Smoke Conflict")
            comp = actor.skeletal_mesh_component
            comp.set_skeletal_mesh_asset(mesh)
            stylize_actor(actor, ROOT)
            self.assertEqual(comp.get_num_materials(), 2)
            comp.set_material(0, self.instance)
            comp.set_material(1, ensure_style_library(ROOT + "/Style")["M_Translucent"])
            comp.empty_material_slots_overlay_material()
            before = list(comp.get_materials())
            with self.assertRaisesRegex(RuntimeError, "different material"):
                stylize_actor(actor, ROOT)
            self.assertEqual(list(comp.get_materials()), before)
            self.assertFalse(any(comp.get_editor_property("material_slots_overlay_material")))
        finally:
            actors.destroy_actor(actor)

    def test_shader_defaults_are_matte(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        default = lib.get_material_default_scalar_parameter_value
        for material in (self.material, *(styles[f"M_{name}"] for name in PARTS)):
            for key in ("Specular", "RimStrength", "MatCapStrength"):
                self.assertEqual(default(material, key), 0, f"{material.get_name()} {key}")
        self.assertEqual(default(styles["M_Hair"], "HairBandStrength"), 0)
        for name in ("Hair", "Body"):
            ink = lib.get_material_instance_vector_parameter_value(styles[f"MI_Outline_{name}"], "OutlineColor")
            self.assertEqual(ink.r, ink.b, name)

    def test_gloss_comes_only_from_the_source(self):
        lib = unreal.MaterialEditingLibrary
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        parent = tools.create_asset("M_MToonLike", ROOT, unreal.Material, unreal.MaterialFactoryNew())
        rim = lib.create_material_expression(parent, unreal.MaterialExpressionVectorParameter)
        rim.set_editor_property("parameter_name", "mtoon_RimColor")
        self.assertTrue(lib.connect_material_property(rim, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
        lib.recompile_material(parent)
        rimmed = tools.create_asset("MI_Rimmed", ROOT, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(rimmed, parent)
        lib.set_material_instance_vector_parameter_value(rimmed, "mtoon_RimColor", unreal.LinearColor(0.5, 0.5, 0.5, 1))
        lib.update_material_instance(rimmed)
        plain = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        scalar = lib.get_material_instance_scalar_parameter_value
        for name, source, strength in (("Plain", plain, 0), ("Rimmed", rimmed, 1)):
            for part in ("Hair", "Body"):
                with self.subTest(name=name, part=part):
                    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
                    try:
                        actor.set_actor_label(f"Gloss {name} {part}")
                        mesh = actor.get_component_by_class(unreal.StaticMeshComponent)
                        mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
                        mesh.set_material(0, source)
                        stylize_actor(actor, ROOT, part=part)
                        result = mesh.get_material(0)
                        self.assertEqual(scalar(result, "Specular"), 0)
                        self.assertEqual(scalar(result, "RimStrength"), strength)
                        if part == "Hair":
                            self.assertEqual(scalar(result, "HairBandStrength"), 0)
                            tint = lib.get_material_instance_vector_parameter_value(result, "StyleTint")
                            self.assertEqual((tint.r, tint.g, tint.b), (1, 1, 1))
                    finally:
                        actors.destroy_actor(actor)

    def test_authored_lens_stays_visible(self):
        lib = unreal.MaterialEditingLibrary
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        parent = tools.create_asset("M_MToonLens", ROOT, unreal.Material, unreal.MaterialFactoryNew())
        parent.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        rim = lib.create_material_expression(parent, unreal.MaterialExpressionVectorParameter)
        rim.set_editor_property("parameter_name", "mtoon_RimColor")
        self.assertTrue(lib.connect_material_property(rim, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
        lib.recompile_material(parent)
        mesh = unreal.EditorAssetLibrary.duplicate_asset("/Engine/EngineMeshes/SkeletalCube", ROOT + "/SK_Lens")
        entries = list(mesh.get_editor_property("materials"))
        entries[0].set_editor_property("material_slot_name", unreal.Name("Glasses_Lens"))
        mesh.set_editor_property("materials", entries)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for name, value, strength in (("Plain", 0.0, 0.0), ("Sheen", 0.5, 1.0)):
            with self.subTest(name=name):
                source = tools.create_asset("MI_Lens" + name, ROOT, unreal.MaterialInstanceConstant,
                                            unreal.MaterialInstanceConstantFactoryNew())
                lib.set_material_instance_parent(source, parent)
                lib.set_material_instance_vector_parameter_value(
                    source, "mtoon_RimColor", unreal.LinearColor(value, value, value, 1))
                lib.update_material_instance(source)
                actor = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
                try:
                    actor.set_actor_label("Smoke Lens " + name)
                    comp = actor.skeletal_mesh_component
                    comp.set_skeletal_mesh_asset(mesh)
                    comp.set_material(0, source)
                    stylize_actor(actor, ROOT)
                    scalar = lib.get_material_instance_scalar_parameter_value
                    self.assertAlmostEqual(scalar(comp.get_material(0), "LensClarity"), 0.35, places=5)
                    self.assertAlmostEqual(scalar(comp.get_material(0), "RimStrength"), strength, places=5)
                finally:
                    actors.destroy_actor(actor)

    def test_surface_inputs_preserve_zero_scale_and_source_mask(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        source = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_SurfaceSource", ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(source, styles["M_Face"])
        color = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
        normal = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
        lib.set_material_instance_texture_parameter_value(source, "NormalTexture", normal)
        lib.set_material_instance_scalar_parameter_value(source, "NormalStrength", 0.0)
        lib.set_material_instance_texture_parameter_value(source, "MatCapTexture", color)
        lib.set_material_instance_scalar_parameter_value(source, "MatCapStrength", 0.75)
        lib.set_material_instance_texture_parameter_value(source, "SourceFaceSDF", color)
        lib.set_material_instance_scalar_parameter_value(source, "UseSourceFaceSDF", 1.0)
        lib.update_material_instance(source)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        try:
            actor.set_actor_label("Smoke Surface")
            mesh = actor.get_component_by_class(unreal.StaticMeshComponent)
            mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
            mesh.set_material(0, source)
            stylize_actor(actor, ROOT, part="Face", outline=False)
            result = mesh.get_material(0)
            for key, value in (("NormalTexture", normal), ("MatCapTexture", color), ("SourceFaceSDF", color)):
                self.assertEqual(lib.get_material_instance_texture_parameter_value(result, key), value)
            for key, value in (("NormalStrength", 0), ("MatCapStrength", 0.75),
                               ("UseSourceFaceSDF", 1), ("FaceShadowStrength", 1)):
                self.assertAlmostEqual(lib.get_material_instance_scalar_parameter_value(result, key), value)
            self.assertEqual(stylize_actor(actor, ROOT, part="Face", outline=False), [])
        finally:
            actors.destroy_actor(actor)

    def test_translucent_coverage_and_no_opaque_hull(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        glass = styles["M_Translucent"]
        self.assertEqual(glass.get_blend_mode(), unreal.BlendMode.BLEND_TRANSLUCENT)
        nodes = lib.get_material_expressions(glass)
        self.assertTrue(any(isinstance(node, unreal.MaterialExpressionDepthFade) for node in nodes))
        self.assertTrue(any(isinstance(node, unreal.MaterialExpressionSubstrateWeight) for node in nodes))
        self.assertTrue(any(isinstance(node, unreal.MaterialExpressionSubstrateToonBSDF) for node in nodes))
        source = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_Lens", ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(source, glass)
        lib.set_material_instance_scalar_parameter_value(source, "Opacity", 0.65)
        lib.set_material_instance_vector_parameter_value(source, "BaseColor", unreal.LinearColor(0.3, 0.5, 0.8, 0.5))
        lib.update_material_instance(source)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        try:
            actor.set_actor_label("Smoke Lens")
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
            comp.set_material(0, source)
            created = stylize_actor(actor, ROOT)
            self.assertEqual(len(created), 1)
            instance = comp.get_material(0)
            self.assertEqual(instance.get_blend_mode(), unreal.BlendMode.BLEND_TRANSLUCENT)
            self.assertEqual(instance.get_base_material(), glass)
            self.assertAlmostEqual(lib.get_material_instance_scalar_parameter_value(instance, "Opacity"), 0.325, places=4)
            self.assertAlmostEqual(lib.get_material_instance_vector_parameter_value(instance, "BaseColor").a, 1.0)
            self.assertEqual(lib.get_material_instance_toon_profile_parameter_value(instance, "ToonProfile"),
                             styles["TP_Background"])
            self.assertFalse(any(comp.get_editor_property("material_slots_overlay_material")))
            self.assertEqual(stylize_actor(actor, ROOT), [])
        finally:
            actors.destroy_actor(actor)

    def test_stylize_actor_copies_look_and_sets_outline(self):
        lib = unreal.MaterialEditingLibrary
        source = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_Source", ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(source, self.material)
        texture = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
        lib.set_material_instance_texture_parameter_value(source, "BaseColorTexture", texture)
        lib.set_material_instance_vector_parameter_value(source, "BaseColor", unreal.LinearColor(0.2, 0.4, 0.6, 1))
        overrides = source.get_editor_property("base_property_overrides")
        overrides.set_editor_property("override_blend_mode", True)
        overrides.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        overrides.set_editor_property("override_two_sided", True)
        overrides.set_editor_property("two_sided", True)
        source.set_editor_property("base_property_overrides", overrides)
        lib.update_material_instance(source)

        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        try:
            actor.set_actor_label("Smoke Prop")
            component = actor.get_component_by_class(unreal.StaticMeshComponent)
            component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
            component.set_material(0, source)
            created = stylize_actor(actor, ROOT)
            self.assertEqual(len(created), 2)  # toon instance + its outline instance
            result = component.get_material(0)
            self.assertEqual(result, created[0])
            self.assertEqual(result.get_base_material().get_path_name(),
                             ensure_style_library(ROOT + "/Style")["M_Background"].get_path_name())
            self.assertEqual(lib.get_material_instance_texture_parameter_value(result, "BaseColorTexture"), texture)
            color = lib.get_material_instance_vector_parameter_value(result, "BaseColor")
            self.assertAlmostEqual(color.b, 0.6, places=4)
            self.assertEqual(result.get_blend_mode(), unreal.BlendMode.BLEND_MASKED)
            self.assertTrue(result.get_editor_property("base_property_overrides").get_editor_property("two_sided"))
            self.assertIsNone(component.get_overlay_material())
            overlays = component.get_editor_property("material_slots_overlay_material")
            self.assertEqual(len(overlays), 1)
            self.assertEqual(overlays[0].get_editor_property("parent"),
                             ensure_style_library(ROOT + "/Style")["MI_Outline_Background"])
            # The masked source's texture travels to the outline so its alpha clips the hull.
            self.assertEqual(unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(
                overlays[0], "BaseColorTexture"), texture)
            self.assertEqual(unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(
                overlays[0], "OutlineUseAlpha"), 1.0)
        finally:
            actors.destroy_actor(actor)


def _finish(_delta):
    # Let the directory watcher consume file creation before the same assets are deleted.
    try:
        _cleanup_test_assets()
        unreal.log("MinToon native asset checks passed; visual and target-platform cook validation are still separate.")
    finally:
        unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    return False


if unreal.EditorAssetLibrary.does_directory_exist(ROOT):
    raise RuntimeError(f"{ROOT} already exists; choose a clean test project. Nothing was deleted.")
try:
    result = unittest.TextTestRunner(stream=sys.stdout, verbosity=2).run(
        unittest.defaultTestLoader.loadTestsFromTestCase(NativeAssetTests))
    if not result.wasSuccessful():
        raise RuntimeError("MinToon native asset smoke test failed. Inspect the Output Log.")
except BaseException:
    _cleanup_test_assets()
    raise

unreal.EditorPythonScripting.set_keep_python_script_alive(True)
unreal.register_ticker_callback(_finish, delay=0.1)
