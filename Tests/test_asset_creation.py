"""Test Python argument conversion and error propagation. Engine tests use unreal_smoke.py."""
import sys
from pathlib import Path
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Content" / "Python"))
from mintoon import ToonSettings, create_starter_assets, ensure_style_library, stylize_actor


class ScriptTests(unittest.TestCase):
    def setUp(self):
        self.ue = Mock()
        self.ue.EditorAssetLibrary.does_asset_exist.return_value = False
        self.native = self.ue.MinToonLibrary
        self.enterContext(patch.dict(sys.modules, {"unreal": self.ue}))

    def test_settings_reach_the_editor(self):
        assets = [object(), object(), object()]
        self.native.create_starter_assets.return_value = (assets, "")
        values = ToonSettings(base_color=(0.3, 0.4, 0.7), roughness=0.8, anisotropy=-0.4)
        self.assertEqual(create_starter_assets(settings=values), tuple(assets))
        self.ue.LinearColor.assert_called_once_with(0.3, 0.4, 0.7, 1.0)
        root, settings = self.native.create_starter_assets.call_args.args
        self.assertEqual(root, "/Game/MinToon")
        self.assertEqual(settings.roughness, 0.8)
        self.assertEqual(settings.anisotropy, -0.4)

    def test_reject_existing_assets(self):
        self.ue.EditorAssetLibrary.does_asset_exist.return_value = True
        with self.assertRaises(FileExistsError):
            create_starter_assets()
        self.native.create_starter_assets.assert_not_called()

    def test_editor_failure_propagates(self):
        self.native.create_starter_assets.return_value = ([], "compile failed")
        with self.assertRaisesRegex(RuntimeError, "compile failed"):
            create_starter_assets()
        self.native.ensure_style_library.return_value = ({}, "incomplete")
        with self.assertRaisesRegex(RuntimeError, "incomplete"):
            ensure_style_library()
        self.native.ensure_style_library.assert_called_once_with("/Game/MinToon/V13/Style")

    def test_stylize_arguments(self):
        actor = object()
        self.native.stylize_actor.return_value = ([], "")
        self.assertEqual(stylize_actor(actor, part="Hair", outline=False), [])
        self.native.stylize_actor.assert_called_once_with(actor, "/Game/MinToon/V13", "Hair", False)
