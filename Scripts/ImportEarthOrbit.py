"""Build the Earth orbit materials from the credited Solar System Scope maps."""
import os
from pathlib import Path
import unreal

root = Path(os.environ["SOLAR_TEXTURE_DIR"])
folder = "/Game/SolarSystem"
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary


def texture(name, filename, limit):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    task = unreal.AssetImportTask()
    task.filename = str(root / filename)
    task.destination_path = folder
    task.destination_name = name
    task.automated = task.save = task.replace_existing = True
    tools.import_asset_tasks([task])
    result = assets.load_asset(folder + "/" + name)
    if not result:
        raise RuntimeError("Could not import " + filename)
    result.set_editor_property("max_texture_size", limit)
    assets.save_loaded_asset(result)
    return result


def node(material, kind, x, y, **settings):
    result = edit.create_material_expression(material, kind, x, y)
    for key, value in settings.items():
        result.set_editor_property(key, value)
    return result


def make_material(name, code, textures=None, blend=None):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
    else:
        material = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    if blend is not None:
        material.set_editor_property("blend_mode", blend)
    source = {
        "Normal": node(material, unreal.MaterialExpressionPixelNormalWS, -610, 0),
        "View": node(material, unreal.MaterialExpressionCameraVectorWS, -610, 100),
        "Sun": node(material, unreal.MaterialExpressionVectorParameter, -610, 200,
                    parameter_name="EarthSunDirection", default_value=unreal.LinearColor(1, 0, 0, 0)),
    }
    if textures:
        source["UV"] = node(material, unreal.MaterialExpressionTextureCoordinate, -610, 300)
        for index, (key, value) in enumerate(textures.items()):
            source[key] = node(material, unreal.MaterialExpressionTextureObject, -610, 400 + index * 110, texture=value)
    inputs = []
    for key in source:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", key)
        inputs.append(item)
    shader = node(material, unreal.MaterialExpressionCustom, -275, 0, code=code, inputs=inputs,
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4 if blend else unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for key, expression in source.items():
        edit.connect_material_expressions(expression, "", shader, key)
    if blend is None:
        edit.connect_material_property(shader, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        rgb = node(material, unreal.MaterialExpressionComponentMask, 50, 0, r=True, g=True, b=True, a=False)
        opacity = node(material, unreal.MaterialExpressionComponentMask, 50, 125, r=False, g=False, b=False, a=True)
        for mask, target in ((rgb, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (opacity, unreal.MaterialProperty.MP_OPACITY)):
            if not edit.connect_material_expressions(shader, "", mask, ""):
                raise RuntimeError("Could not connect shader output for " + name)
            edit.connect_material_property(mask, "", target)
    edit.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Could not save " + name)


surface = texture("T_EarthOrbit", "earth_daymap_detail.jpg", 8192)
clouds = texture("T_EarthCloudDeck", "earth_clouds_detail.jpg", 4096)

if not os.environ.get("EARTH_REPAIR"):
    make_material("M_EarthOrbit", """
float3 n = normalize(Normal), v = normalize(View), l = normalize(Sun.xyz);
float daylight = smoothstep(-0.08, 0.17, dot(n,l));
float diffuse = max(0.0, dot(n,l));
float3 color = Texture2DSample(Surface, SurfaceSampler, UV).rgb;
float ocean = smoothstep(0.018, 0.075, color.b - max(color.g, color.r)) * (1.0 - smoothstep(0.14, 0.36, color.r));
float cloudShadow = Texture2DSample(Cloud, CloudSampler, UV + float2(0.0008, -0.0006)).r;
float shade = 1.0 - 0.28 * smoothstep(0.10, 0.68, cloudShadow);
float glint = pow(saturate(dot(n, normalize(l + v + 0.00001))), 115.0) * ocean * daylight * shade;
float limb = pow(1.0 - saturate(dot(n,v)), 4.0);
float3 ground = color * (0.025 + diffuse * 1.25) * shade;
return ground + glint * float3(0.42,0.54,0.59) + limb * daylight * float3(0.035,0.14,0.29);
""", {"Surface": surface, "Cloud": clouds})

make_material("M_EarthCloudDeck", """
float3 n = normalize(Normal), l = normalize(Sun.xyz);
float density = Texture2DSample(Cloud, CloudSampler, UV).r;
float lightSide = Texture2DSample(Cloud, CloudSampler, UV + float2(0.0007,-0.00045)).r;
float day = smoothstep(-0.09, 0.25, dot(n,l));
float relief = clamp((density - lightSide) * 1.8, -0.22, 0.23);
float shade = 0.02 + day * (0.25 + 0.58 * saturate(dot(n,l)) + relief);
return float4(shade * float3(0.78,0.88,0.98), 0.91 * smoothstep(0.08,0.74,density));
""", {"Cloud": clouds}, unreal.BlendMode.BLEND_TRANSLUCENT)

make_material("M_EarthAirglow", """
float3 n = normalize(Normal), v = normalize(View), l = normalize(Sun.xyz);
float edge = pow(1.0 - saturate(dot(n,v)), 7.0);
float daylight = smoothstep(-0.24, 0.35, dot(n,l));
float sunset = smoothstep(-0.34,-0.12,dot(n,l)) * (1.0 - smoothstep(-0.07,0.30,dot(n,l)));
float3 scatter = daylight * float3(0.09,0.43,0.98) + sunset * float3(0.33,0.13,0.045);
return float4(scatter, 0.55 * edge);
""", blend=unreal.BlendMode.BLEND_ADDITIVE)
