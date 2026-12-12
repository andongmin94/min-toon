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
PARTS = {"Body": (0.42, 1.0, 1.45, 0.0, 6.0), "Face": (0.18, 1.0, 1.6, 0.0, 2.0),
         "Hair": (0.40, 1.0, 1.4, 0.0, 6.0), "Background": (0.40, 1.0, 1.85, 1.0, 4.0)}


def _cleanup_test_assets():
    # Remove the user of the temporary mask first. UE force-delete nulls texture references.
    face = ROOT + "/Style/M_MinToon_Face"
    if unreal.EditorAssetLibrary.does_asset_exist(face) and not unreal.EditorAssetLibrary.delete_asset(face):
        raise RuntimeError(f"Could not remove {face}.")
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
            self.assertEqual(len(saved), 17)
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
                         {"Roughness", "Specular", "Anisotropy", "RimPower", "RimStrength"})
        self.assertEqual(set(map(str, unreal.MaterialEditingLibrary.get_vector_parameter_names(self.material))),
                         {"BaseColor", "RimColor", "EmissiveColor"})
        self.assertEqual(set(map(str, unreal.MaterialEditingLibrary.get_texture_parameter_names(self.material))),
                         {"BaseColorTexture"})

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
        for key in ("Outline", "M_Translucent", *(f"M_{name}" for name in PARTS)):
            self.assertTrue(library[key].get_editor_property("used_with_morph_targets"), key)
        # Second call loads the same set instead of creating or overwriting.
        self.assertEqual(ensure_style_library(ROOT + "/Style")["M_Body"], library["M_Body"])

    def test_face_shadow_parameters_and_mask(self):
        lib = unreal.MaterialEditingLibrary
        styles = ensure_style_library(ROOT + "/Style")
        face = styles["M_Face"]
        names = set(map(str, lib.get_scalar_parameter_names(face)))
        self.assertTrue({"FaceShadowStrength", "FaceShadowSoftness", "FaceYaw"} <= names)
        self.assertIn("FaceSDF", map(str, lib.get_texture_parameter_names(face)))
        self.assertNotIn("FaceSDF", map(str, lib.get_texture_parameter_names(styles["M_Body"])))
        mask = styles["FaceSDF"]
        self.assertIsInstance(mask, unreal.Texture2D)
        self.assertEqual(lib.get_material_default_texture_parameter_value(face, "FaceSDF"), mask)
        self.assertFalse(mask.get_editor_property("srgb"))
        self.assertEqual(mask.get_editor_property("compression_settings"), unreal.TextureCompressionSettings.TC_MASKS)
        self.assertIn("OutlineMaxWidth", map(str, lib.get_scalar_parameter_names(styles["Outline"])))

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
