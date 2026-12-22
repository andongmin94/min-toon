"""Optional Python calls into the MinToon C++ editor module."""
from .settings import ToonSettings, asset_paths, require_root

STYLE_ROOT = "/Game/MinToon/V13"


def _checked(result):
    assets, error = result
    if error:
        raise RuntimeError(str(error))
    return assets


def check_renderer():
    import unreal
    error = unreal.MinToonLibrary.check_renderer()
    if error:
        raise RuntimeError(str(error))


def create_starter_assets(root: str = "/Game/MinToon", settings: ToonSettings | None = None):
    import unreal
    values = settings or ToonSettings()
    for path in asset_paths(root):
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            raise FileExistsError(f"MinToon will not overwrite {path}.")
    native = unreal.MinToonSettings()
    native.base_color = unreal.LinearColor(*values.base_color, 1.0)
    native.roughness = values.roughness
    native.specular = values.specular
    native.anisotropy = values.anisotropy
    native.diffuse_indirect_scale = values.diffuse_indirect_scale
    native.specular_indirect_scale = values.specular_indirect_scale
    return tuple(_checked(unreal.MinToonLibrary.create_starter_assets(root, native)))


def ensure_style_library(root: str = STYLE_ROOT + "/Style"):
    import unreal
    require_root(root)
    return dict(_checked(unreal.MinToonLibrary.ensure_style_library(root)))


def stylize_actor(actor, root: str = STYLE_ROOT, part: str | None = None, outline: bool = True):
    import unreal
    require_root(root)
    return list(_checked(unreal.MinToonLibrary.stylize_actor(actor, root, part or "", outline)))


def apply_lighting_preset():
    import unreal
    error = unreal.MinToonLibrary.apply_lighting_preset()
    if error:
        raise RuntimeError(str(error))
