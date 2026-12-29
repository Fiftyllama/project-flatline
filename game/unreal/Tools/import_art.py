"""Makes the retro look's assets in /Game/Art from Art/tiles and Art/models.json. Re-running replaces them.
Run with Tools\\make-art.bat, which also writes those files first."""
import json
import os
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
ART = ROOT / "Art"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def fresh(name, folder, cls, factory):
    path = f"{folder}/{name}"
    if lib.does_asset_exist(path):
        asset = lib.load_asset(path)
        if asset and isinstance(asset, cls):
            return asset
        lib.delete_asset(path)
    return tools.create_asset(name, folder, cls, factory)


# ---- Textures ----
files = sorted((ART / "tiles").glob("*.png"))
layers = {f.stem[3:]: int(f.stem[:2]) for f in files}
tasks = []
for f in files:
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = str(f), "/Game/Art/Tiles", f"T_{f.stem[3:]}"
    t.automated = t.replace_existing = t.save = True
    tasks.append(t)
tools.import_asset_tasks(tasks)
singles = []
for f in files:
    tex = lib.load_asset(f"/Game/Art/Tiles/T_{f.stem[3:]}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
    singles.append(tex)
array = fresh("TA_Retro", "/Game/Art", unreal.Texture2DArray, unreal.Texture2DArrayFactory())
array.set_editor_property("source_textures", [])  # the same list again would not be read again
array.set_editor_property("source_textures", singles)
array.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
array.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
array.set_editor_property("srgb", True)
lib.save_loaded_asset(array)


# ---- Materials ----
class Graph:
    def __init__(self, name, **settings):
        self.m = fresh(name, "/Game/Art", unreal.Material, unreal.MaterialFactoryNew())
        mel.delete_all_material_expressions(self.m)
        for key, value in settings.items():
            self.m.set_editor_property(key, value)
        self.n = 0

    def add(self, cls, **settings):
        self.n += 1
        node = mel.create_material_expression(self.m, cls, -300 * (self.n % 6) - 200, 160 * (self.n // 6))
        for key, value in settings.items():
            node.set_editor_property(key, value)
        return node

    def scalar(self, name, value):
        return self.add(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def color(self, name, *value):
        return self.add(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*value))

    def code(self, text, kind, **inputs):
        node = self.add(unreal.MaterialExpressionCustom, code=text, output_type=kind)
        entries = []
        for name in inputs:
            entry = unreal.CustomInput()
            entry.set_editor_property("input_name", name)
            entries.append(entry)
        node.set_editor_property("inputs", entries)
        for name, source in inputs.items():
            pin = ""
            if isinstance(source, tuple):
                source, pin = source
            assert mel.connect_material_expressions(source, pin, node, name), name
        return node

    def sample(self, coords):
        node = self.add(unreal.MaterialExpressionTextureSampleParameter2DArray, parameter_name="Tiles", texture=array, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        assert mel.connect_material_expressions(coords, "", node, "UVs") or mel.connect_material_expressions(coords, "", node, "Coordinates"), "coordinates"
        return node

    def out(self, node, prop, pin=""):
        assert mel.connect_material_property(node, pin, prop), prop

    def done(self, *usages):
        for usage in usages:
            mel.set_material_usage(self.m, usage)
        mel.recompile_material(self.m)
        lib.save_loaded_asset(self.m)
        return self.m


F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
P = unreal.MaterialProperty

# For models: everything about a face is in its texture coordinates.
g = Graph("M_Retro", used_with_skeletal_mesh=True)
uv, look, mask = (g.add(unreal.MaterialExpressionTextureCoordinate, coordinate_index=i) for i in range(3))
coords = g.code("return float3(UV, round(Look.x));", F3, UV=uv, Look=look)
tile = g.sample(coords)
tint, state = g.color("Tint", 1, 1, 1, 1), g.color("State", 0, 0, 0, 0)
base = g.code("float3 c = Tile.rgb * Look.y * 1.6 * lerp(1, Tint.rgb, Mask.x); float l = dot(c, float3(.3, .6, .1)); return lerp(c, State.rgb * (.35 + 1.6 * l), State.a);",
              F3, Tile=(tile, "RGB"), Look=look, Tint=tint, Mask=mask, State=(state, "RGBA"))
g.out(base, P.MP_BASE_COLOR)
# Screens and lamps shine by themselves.
glow = g.code(f"float s = abs(Look.x - {layers['screen']}) < .5 ? 1.4 : 0; return Tile.rgb * Tile.rgb * s * 3;", F3, Tile=(tile, "RGB"), Look=look)
g.out(glow, P.MP_EMISSIVE_COLOR)
metals = [layers[n] for n in ("gunmetal", "steel_worn", "brass", "glass", "white_steel")]
metal = g.code("return (" + " || ".join(f"abs(Look.x - {i}) < .5" for i in metals) + ") ? 1 : 0;", F1, Look=look)
g.out(g.code("return lerp(.95, .5 - .25 * dot(Tile.rgb, .333), M);", F1, Tile=(tile, "RGB"), M=metal), P.MP_ROUGHNESS)
g.out(g.code("return lerp(.12, .55, M);", F1, M=metal), P.MP_SPECULAR)
retro = g.done()

# For the ground and plain walls: the texture is laid out in the world, so boxes of any size match.
g = Graph("M_RetroWorld")
place, normal = g.add(unreal.MaterialExpressionWorldPosition), g.add(unreal.MaterialExpressionVertexNormalWS)
layer, other, texel, blend = g.scalar("Layer", layers["concrete"]), g.scalar("Other", layers["mud"]), g.scalar("Texel", 0.5), g.scalar("Blend", 0)
flat = "float3 p = WSDemote(P); float3 n = abs(N); float2 q = n.z > .7 ? p.xy : n.x > n.y ? float2(p.y, -p.z) : float2(p.x, -p.z);"
near = g.sample(g.code(flat + " return float3(q * Texel / 64, round(Layer));", F3, P=place, N=normal, Texel=texel, Layer=layer))
second = g.sample(g.code(flat + " return float3(q * Texel / 64, round(Layer));", F3, P=place, N=normal, Texel=texel, Layer=other))
again = g.sample(g.code(flat + " return float3((q.yx * float2(1, -1) * .71 + q * .17) * Texel / 64 + .37, round(Layer));", F3, P=place, N=normal, Texel=texel, Layer=layer))
broad = g.sample(g.code(flat + f" return float3(q * Texel / 1100, {layers['concrete']});", F3, P=place, N=normal, Texel=texel))
tint = g.color("Tint", 1, 1, 1, 1)
base = g.code("""float3 p = WSDemote(P) / 100;
float n = sin(p.x * .083 + 2 * sin(p.y * .061)) + sin(p.y * .107 + 1.7 * sin(p.x * .049)) + .6 * sin(p.x * .31 + p.y * .23) + .4 * sin(p.y * .57 - p.x * .41);
float grit = dot(A.rgb - B.rgb, .333) * 3 + dot(Broad.rgb, .333);
float t = smoothstep(-.35, .55, n * .5 + grit) * Blend;
float mixed = smoothstep(-.4, .4, sin(p.x * .37 + 1.3 * sin(p.y * .29)) + sin(p.y * .43 - 1.1 * sin(p.x * .19))) * saturate(Blend);
float3 c = lerp(lerp(A.rgb, A2.rgb, mixed), B.rgb, t);
return c * Tint.rgb * (.82 + .8 * dot(Broad.rgb, .333)) * (1 + .1 * sin(p.x * .9 + p.z) * sin(p.y * .7 - p.z));""",
              F3, A=(near, "RGB"), A2=(again, "RGB"), B=(second, "RGB"), Broad=(broad, "RGB"), Tint=tint, Blend=blend, P=place)
g.out(base, P.MP_BASE_COLOR)
g.out(g.scalar("Roughness", 0.95), P.MP_ROUGHNESS)
g.out(g.scalar("Specular", 0.12), P.MP_SPECULAR)
world = g.done()

# The sky: a painted sheet of cloud on a dome, as it was done then. It also gives the shade its light.
g = Graph("M_Sky", shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, is_sky=True)
place, eye = g.add(unreal.MaterialExpressionWorldPosition), g.add(unreal.MaterialExpressionCameraPositionWS)
ray = "float3 d = normalize(WSDemote(P) - Eye); float2 q = d.xy / (abs(d.z) + .16);"
low = g.sample(g.code(ray + f" return float3(q * .16, {layers['overcast']});", F3, P=place, Eye=eye))
high = g.sample(g.code(ray + f" return float3(q.yx * .43 + .3, {layers['overcast']});", F3, P=place, Eye=eye))
strength = g.scalar("Strength", 1)
sky = g.code("float3 d = normalize(WSDemote(P) - Eye); float n = saturate(A.r * .7 + B.r * .3); float3 c = lerp(float3(.17, .175, .185), float3(.52, .49, .44), smoothstep(.25, .95, n)); float h = saturate(1 - abs(d.z) * 3.2); return lerp(c, float3(.40, .37, .325), h * h) * S;",
             F3, P=place, Eye=eye, A=(low, "RGB"), B=(high, "RGB"), S=strength)
g.out(sky, P.MP_EMISSIVE_COLOR)
g.done()

# Flames, tracers and sparks.
g = Graph("M_Glow", shading_model=unreal.MaterialShadingModel.MSM_UNLIT, blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True, enable_responsive_aa=True)  # or smoothing over time erases a flying tracer
color, power = g.color("Color", 1, .6, .25, 1), g.scalar("Power", 3.2)
g.out(g.code("return C.rgb * S;", F3, C=color, S=power), P.MP_EMISSIVE_COLOR)
g.done()

# Dust and blood in the air: hard-edged and dithered, as the old machines did it.
g = Graph("M_Puff", blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True)
color, solid = g.color("Color", .3, .26, .2, 1), g.scalar("Solid", 1)
g.out(color, P.MP_BASE_COLOR)
g.out(g.code("int2 p = int2(Parameters.SvPosition.xy / 2) & 3; float d[16] = {0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5}; return Solid - (d[p.y * 4 + p.x] + .5) / 16 + .333;", F1, Solid=solid), P.MP_OPACITY_MASK)
g.out(g.scalar("Roughness", 1), P.MP_ROUGHNESS)
g.done()


def instance(name, **values):
    mi = fresh(name, "/Game/Art", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, world)
    for key, value in values.items():
        if key == "Tint":
            mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value, 1))
        else:
            mel.set_material_instance_scalar_parameter_value(mi, key, value)
    lib.save_loaded_asset(mi)


instance("MI_Ground", Layer=layers["grass"], Other=layers["mud"], Blend=1, Texel=0.4)
instance("MI_Floor", Layer=layers["concrete"], Texel=0.9, Tint=(0.8, 0.78, 0.74))
instance("MI_Mud", Layer=layers["mud"], Texel=0.5)
instance("MI_Road", Layer=layers["asphalt"], Other=layers["mud"], Blend=1, Texel=0.5)
instance("MI_Concrete", Layer=layers["concrete"], Texel=0.6)
instance("MI_Brick", Layer=layers["brick"], Other=layers["plaster"], Blend=0.35, Texel=0.8)
instance("MI_Plaster", Layer=layers["plaster"], Other=layers["concrete"], Blend=0.8, Texel=0.6)
instance("MI_Planks", Layer=layers["planks"], Texel=0.8)
instance("MI_Tin", Layer=layers["corrugated"], Texel=0.6)
instance("MI_Tarp", Layer=layers["tarp"], Texel=0.6)

# ---- Models ----
models = json.loads((ART / "models.json").read_text())
glowing = {"flash": "M_Glow", "puff": "M_Puff"}
bad = []
for name, m in models.items():
    p, uv, n = m["p"], m["uv"], len(m["layer"]) * 3
    mesh = fresh(f"SM_{name}", "/Game/Art/Models", unreal.StaticMesh, None)
    ok = unreal.ArtBuilder.build_mesh(mesh, [unreal.Vector(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]) for i in range(n)], [unreal.Vector2D(uv[i * 2], uv[i * 2 + 1]) for i in range(n)],
                                      [unreal.Vector2D(m["layer"][i // 3], m["shade"][i]) for i in range(n)], [m["mask"][i // 3] for i in range(n)], lib.load_asset(f"/Game/Art/{glowing.get(name, 'M_Retro')}"))
    if not ok or not lib.save_loaded_asset(mesh):
        bad.append(name)
# ---- Soldiers: skinned bodies on one skeleton ----
data = json.loads((ART / "soldiers.json").read_text())
names = [b[0] for b in data["bones"]]
if lib.does_asset_exist("/Game/Art/Models/SKEL_soldier"):
    raise RuntimeError("run this through make-art.bat, which removes the old soldiers first")
skeleton = unreal.ArtBuilder.new_skeleton("/Game/Art/Models", "SKEL_soldier")
for kind, m in {**data["bodies"], **data["gear"]}.items():
    n = len(m["layer"]) * 3
    body = unreal.ArtBuilder.new_body("/Game/Art/Models", f"SK_{kind}")
    ok = unreal.ArtBuilder.build_body(body, skeleton, names, [names.index(b[1]) if b[1] else -1 for b in data["bones"]], [unreal.Vector(*b[2]) for b in data["bones"]],
                                      [unreal.Vector(*m["p"][i * 3:i * 3 + 3]) for i in range(n)], [unreal.Vector2D(*m["uv"][i * 2:i * 2 + 2]) for i in range(n)], [unreal.Vector2D(m["layer"][i // 3], m["shade"][i]) for i in range(n)],
                                      [m["mask"][i // 3] for i in range(n)], m["slot"], data["slots"] if kind in data["bodies"] else ["gear"], m["bones"], m["weights"], lib.load_asset("/Game/Art/M_Retro"))
    if not ok or not lib.save_loaded_asset(body, False):
        bad.append(f"SK_{kind}")
if not lib.save_loaded_asset(skeleton, False):
    bad.append("SKEL_soldier")
unreal.log(f"ART tiles={len(files)} models={len(models)} failed={bad} shader_errors={[str(e) for mat in (retro, world) for e in (mel.get_statistics(mat).num_pixel_shader_instructions,)]}")
