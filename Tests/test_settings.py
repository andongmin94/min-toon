"""Pure Python tests only. These do not simulate or validate Unreal Engine."""
from dataclasses import FrozenInstanceError
from pathlib import Path
import json
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Content" / "Python"))
from mintoon import ToonSettings
from mintoon.settings import asset_paths


class SettingsTests(unittest.TestCase):
    def test_defaults_and_boundary_values(self):
        ToonSettings()
        ToonSettings(base_color=(0, 1, 0), roughness=0, specular=1, anisotropy=-1,
                     diffuse_indirect_scale=0, specular_indirect_scale=2)
        ToonSettings(anisotropy=1)

    def test_invalid_scalar_values(self):
        for field in ("roughness", "specular", "anisotropy", "diffuse_indirect_scale", "specular_indirect_scale"):
            for value in (float("nan"), float("inf"), -float("inf"), True, "0.5"):
                with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                    ToonSettings(**{field: value})
        for field in ("roughness", "specular", "diffuse_indirect_scale", "specular_indirect_scale"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                ToonSettings(**{field: -0.1})
        for field, value in (("roughness", 1.1), ("specular", 1.1), ("anisotropy", -1.1), ("anisotropy", 1.1)):
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                ToonSettings(**{field: value})

    def test_color(self):
        for color in ((1, 1), (1, 1, 1, 1), (0, 0, -0.1), (0, 1.1, 0), (float("nan"), 0, 0)):
            with self.subTest(color=color), self.assertRaises(ValueError):
                ToonSettings(base_color=color)

    def test_color_input_is_copied(self):
        color = [0.65, 0.35, 0.18]
        settings = ToonSettings(base_color=color)
        color[0] = -1
        color.append(1)
        self.assertEqual(settings.base_color, (0.65, 0.35, 0.18))

    def test_settings_are_immutable(self):
        with self.assertRaises(FrozenInstanceError):
            ToonSettings().roughness = 0.9

    def test_paths(self):
        self.assertEqual(asset_paths("/Game/MinToon"), (
            "/Game/MinToon/TP_MinToon", "/Game/MinToon/M_MinToon", "/Game/MinToon/MI_MinToon"))
        self.assertEqual(len(asset_paths("/Game/Characters/Hero_01")), 3)
        for path in ("/Engine/MinToon", "/Game", "/Game/../Engine", "/Game//A", "/Game/A/", "C:/Game/A", "/Game/A B"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                asset_paths(path)

    def test_descriptor(self):
        data = json.loads((ROOT / "MinToon.uplugin").read_text(encoding="utf-8"))
        project = json.loads((ROOT / "Tests/Project/MinToonValidation.uproject").read_text(encoding="utf-8"))
        self.assertEqual(data["EngineVersion"], "5.9.0")
        self.assertEqual(project["EngineAssociation"], "5.9")
        self.assertEqual([("MinToonEditor", "Editor")], [(m["Name"], m["Type"]) for m in data["Modules"]])
        self.assertNotIn("PythonScriptPlugin", {p["Name"] for p in data.get("Plugins", [])})
        self.assertIn("PythonScriptPlugin", {p["Name"] for p in project["Plugins"] if p["Enabled"]})
        self.assertTrue((ROOT / "Source/MinToonEditor/MinToonEditor.Build.cs").is_file())


if __name__ == "__main__":
    unittest.main()
