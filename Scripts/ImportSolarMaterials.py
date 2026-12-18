"""Import the credited Solar System Scope images supplied in SOLAR_TEXTURE_DIR."""
import os
from pathlib import Path
import unreal

source = Path(os.environ["SOLAR_TEXTURE_DIR"])
folder = "/Game/SolarSystem"
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary
for name, file, unlit in (
    ("Earth", "earth_daymap.jpg", False),
    ("Moon", "moon.jpg", False),
    ("Saturn", "saturn.jpg", False),
    ("Mars", "mars.jpg", False),
    ("Venus", "venus_atmosphere.jpg", False),
    ("Rings", "saturn_ring_alpha.png", False),
    ("Sun", "sun.jpg", True),
    ("Stars", "stars_clean.jpg", True),
    ("Clouds", "earth_clouds.jpg", False),
):
    only = os.environ.get("SOLAR_IMPORT_ONLY")
    if only and name not in only.split(","):
        continue
    task = unreal.AssetImportTask()
    task.filename = str(source / file)
    task.destination_path = folder
    task.destination_name = "T_" + name
    task.automated = task.save = task.replace_existing = True
    tools.import_asset_tasks([task])
    texture = assets.load_asset(folder + "/T_" + name)
    if not texture:
        raise RuntimeError("Texture import failed: " + file)
    if name == "Stars":
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property("never_stream", True)
        if not assets.save_loaded_asset(texture):
            raise RuntimeError("Could not save uncompressed star texture")
    material_path = folder + "/M_" + name
    if assets.does_asset_exist(material_path):
        material = assets.load_asset(material_path)
    else:
        material = tools.create_asset("M_" + name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if unlit:
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    if name in ("Stars", "Rings"):
        material.set_editor_property("two_sided", True)
    if name in ("Rings", "Clouds"):
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        material.set_editor_property("opacity_mask_clip_value", 0.25 if name == "Clouds" else 0.15)
    if name == "Stars":
        material.set_editor_property("is_sky", False)
    sample = edit.create_material_expression(material, unreal.MaterialExpressionTextureSample, -320, 0)
    sample.texture = texture
    if name == "Stars":
        multiply = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, -100, 0)
        multiply.set_editor_property("const_b", 0.52)
        edit.connect_material_expressions(sample, "RGB", multiply, "A")
        edit.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    elif name == "Sun":
        core = edit.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -330, 135)
        core.set_editor_property("constant", unreal.LinearColor(1.0, 0.86, 0.64, 1.0))
        mix = edit.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -175, 0)
        mix.set_editor_property("const_alpha", 0.82)
        edit.connect_material_expressions(sample, "RGB", mix, "A")
        edit.connect_material_expressions(core, "", mix, "B")
        strength = edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -175, 155)
        strength.set_editor_property("parameter_name", "SolarEmissive")
        strength.set_editor_property("default_value", 24.0)
        multiply = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, 0, 0)
        edit.connect_material_expressions(mix, "", multiply, "A")
        edit.connect_material_expressions(strength, "", multiply, "B")
        edit.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        edit.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    if name in ("Rings", "Clouds"):
        edit.connect_material_property(sample, "A" if name == "Rings" else "R", unreal.MaterialProperty.MP_OPACITY_MASK)
    if not unlit:
        for property_id, value in ((unreal.MaterialProperty.MP_ROUGHNESS, 0.85), (unreal.MaterialProperty.MP_SPECULAR, 0.08)):
            constant = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -290, 160)
            constant.set_editor_property("r", value)
            edit.connect_material_property(constant, "", property_id)
    edit.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Could not save material: " + name)
