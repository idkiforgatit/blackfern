"""Builds the whole game content: textures, materials, meshes, creatures, sounds and the map.
Run from Tools > Build Blackfern. Safe to run again: finished assets are kept unless their source file changed or FORCE is True.
Every step is guarded; problems are listed in the log and in Saved/BlackfernBuildReport.txt.
The work is cut into small pieces with editor frames in between. Unreal finishes its background work and frees memory only
in those frames: done in one go, the import once needed more memory than the PC had."""
import glob, json, os, time, traceback, unreal, zlib
FORCE = False
ROOT = unreal.SystemLibrary.convert_to_absolute_path(unreal.Paths.project_dir()); SRC = os.path.join(ROOT, "ImportAssets"); G = "/Game/Blackfern"
EAL, MEL, AT = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
REPORT = []; NOW = [0, 0, ""]; SAVED = os.path.join(ROOT, "Saved"); STAMPS = {}
def note(t, bad=False): REPORT.append(("PROBLEM  " if bad else "ok       ") + t); (unreal.log_warning if bad else unreal.log)("Blackfern: " + t)
def trouble(what, x): note("%s: %s [%s]" % (what, str(x).replace("\n", " ")[:400], ", ".join("line %d" % e.lineno for e in traceback.extract_tb(x.__traceback__)[-3:])), True)
def guard(what, f, *a, **k):
    try: return f(*a, **k)
    except Exception as x: trouble(what, x)
def exists(p): return EAL.does_asset_exist(p)
def write(name, text):
    os.makedirs(SAVED, exist_ok=True); tmp = os.path.join(SAVED, name + ".part")
    with open(tmp, "w", encoding="utf-8") as f: f.write(text)
    os.replace(tmp, os.path.join(SAVED, name))
def progress(i, n, what, more=""): NOW[:] = [i, n, what]; write("BlackfernProgress.txt", "%d/%d %s%s" % (i, n, what, more))
def pending():
    """How much Unreal is still doing in the background."""
    t = getattr(unreal, "BFBuildTools", None); return t.pending_work() if t else 0
def release():
    t = getattr(unreal, "BFBuildTools", None)
    if t: t.release_memory()
def rest():
    """Saves, gives Unreal time to finish what it is doing, then frees memory. Use: yield from rest()"""
    guard("saving", save); yield; guard("freeing memory", release)
def stamp(src):
    with open(src, "rb") as f: return "%08x" % zlib.crc32(f.read())
def current(src, asset):
    """True when the asset exists and was made from this very file (an asset without a stamp counts as current)."""
    return not FORCE and exists(asset) and STAMPS.get(asset, "") in ("", stamp(src))
def save():
    """Saves after every step, so a build that stops halfway carries on from there."""
    if not unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True): note("not every new asset could be saved", True)
    write("BlackfernImported.json", json.dumps({k: v for k, v in STAMPS.items() if exists(k)}, indent=0, sort_keys=True))
def setp(o, **k):
    for n, v in k.items():
        try: o.set_editor_property(n, v)
        except Exception as x: note("%s.%s not set (%s)" % (type(o).__name__, n, str(x).split("\n")[0][:90]), True)
def keep(o, **k): setp(o, **{n: v for n, v in k.items() if o.get_editor_property(n) != v}) # an unchanged value would still rebuild the asset
def enum(cls, *names):
    for n in names:
        if hasattr(cls, n): return getattr(cls, n)
    raise AttributeError("%s has none of %s" % (cls, names))
def task(path, dest, name=None):
    t = unreal.AssetImportTask(); setp(t, filename=path, destination_path=dest, automated=True, replace_existing=True, save=False)
    if name: setp(t, destination_name=name)
    return t

# ------------------------------------------------------------------ textures and sounds
def dress_texture(a):
    t = EAL.load_asset(a); s = t.get_name()
    if s.endswith("_Normal"): keep(t, compression_settings=unreal.TextureCompressionSettings.TC_NORMALMAP, srgb=False, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    elif s.endswith(("_ORM", "_ORH", "Splat")): keep(t, compression_settings=unreal.TextureCompressionSettings.TC_MASKS, srgb=False)
def dress_sound(a):
    s = EAL.load_asset(a); keep(s, looping=s.get_name().endswith(("Loop", "MenuDrone", "ChaseMusic")))
def files(step, what, pattern, folder, dress, batch):
    """Imports a kind of file in small batches. The stamp comes last, so a file counts as done only when it really is."""
    todo = []; have = 0; every = sorted(glob.glob(SRC + pattern))
    for p in every:
        a = "%s/%s/%s" % (G, folder, os.path.splitext(os.path.basename(p))[0]); new = not current(p, a)
        if new or not STAMPS.get(a): todo.append((p, a, new))
    for i in range(0, len(todo), batch):
        part = todo[i:i + batch]; progress(step, STEPS, "%s, %d of %d" % (what, i + len(part), len(todo))); fresh = [task(p, G + "/" + folder, a.split("/")[-1]) for p, a, new in part if new]
        if fresh: guard("import " + what, AT.import_asset_tasks, fresh)
        for p, a, new in part:
            if exists(a): guard(a.split("/")[-1], dress, a); STAMPS[a] = stamp(p)
        yield from rest()
    lost = [os.path.basename(p) for p in every if not exists("%s/%s/%s" % (G, folder, os.path.splitext(os.path.basename(p))[0]))]
    note("%d of %d %s%s" % (len(every) - len(lost), len(every), what, ", missing: " + ", ".join(lost[:12]) if lost else ""), bool(lost))
def textures(): return files(1, "textures", "/Textures/*.*", "Textures", dress_texture, 4)
def sounds(): return files(2, "sounds", "/Sounds/*.wav", "Sounds", dress_sound, 12)

# ------------------------------------------------------------------ material graph helper
class M:
    def __init__(s, name, **props):
        s.path = "%s/Materials/%s" % (G, name)
        # Rebuilt in place: deleting it would empty the slots of every mesh that uses it.
        if exists(s.path): s.m = EAL.load_asset(s.path); MEL.delete_all_material_expressions(s.m)
        else: s.m = AT.create_asset(name, G + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        setp(s.m, **props); s.y = 0; s.wide = []; s.kind = "other" if "material_domain" in props else "surface"
    def n(s, kind, **k):
        e = MEL.create_material_expression(s.m, getattr(unreal, "MaterialExpression" + kind), -900, s.y); s.y += 140; setp(e, **k)
        if kind in ("WorldPosition", "TransformPosition"): s.wide.append([e, None])
        return e
    def plain(s, src, pin):
        """World positions are large-world types, which HLSL snippets and plain maths cannot use: turn them into ordinary floats once."""
        for w in s.wide:
            if w[0] is src:
                if not w[1]: w[1] = s.n("TruncateLWC"); s.link(src, pin, w[1], "")
                return w[1], ""
        return src, pin
    def tex(s, name, default, uv=None, normal=False, mask=False):
        k = dict(parameter_name=name, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS); t = EAL.load_asset("%s/Textures/%s" % (G, default)); k["texture"] = t
        k["sampler_type"] = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else (unreal.MaterialSamplerType.SAMPLERTYPE_MASKS if mask else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR); e = s.n("TextureSampleParameter2D", **k)
        if uv: s.link(uv, "", e, "UVs")
        return e
    def scalar(s, name, v): return s.n("ScalarParameter", parameter_name=name, default_value=v)
    def vector(s, name, c): return s.n("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*c))
    def link(s, a, ao, b, bi):
        if not MEL.connect_material_expressions(a, ao, b, bi): note("%s: link %s.%s -> %s.%s failed" % (s.m.get_name(), type(a).__name__, ao, type(b).__name__, bi), True)
    def out(s, e, pin, prop):
        p = getattr(unreal.MaterialProperty, "MP_" + prop, None)
        if p is None: note("%s: %s cannot be set from Python, the engine's default is used" % (s.m.get_name(), prop))
        elif not MEL.connect_material_property(e, pin, p): note("%s: output %s failed" % (s.m.get_name(), prop), True)
    def hlsl(s, code, inputs, kind="CMOT_FLOAT3"):
        e = s.n("Custom", code=code, output_type=getattr(unreal.CustomMaterialOutputType, kind)); l = []
        for name, *_ in inputs: c = unreal.CustomInput(); c.set_editor_property("input_name", name); l.append(c)
        e.set_editor_property("inputs", l)
        for name, src, pin in inputs: s.link(*s.plain(src, pin), e, name)
        return e
    def done(s, *usage):
        # Newer engines also have a flag for plain static meshes. Without its flags a material shows as grey squares in -game.
        if s.kind == "surface": usage += ("STATIC_MESH",)
        for u in usage:
            f = getattr(unreal.MaterialUsage, "MATUSAGE_" + u, None)
            if f is not None: guard("usage", MEL.set_material_usage, s.m, f)
            elif u != "STATIC_MESH": note("%s: no usage flag %s" % (s.m.get_name(), u), True)
        MEL.layout_material_expressions(s.m); MEL.recompile_material(s.m); EAL.save_loaded_asset(s.m); return s.m
SURF = """
// Wetness follows cavities and flat, upward faces. Fine grain breaks up the baked highlight so nothing looks plastic up close.
float n = frac(sin(dot(floor(WP.xyz * 6.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float up = saturate(WN.z); float wet = saturate(Wet * (0.35 + 0.65 * up) * (0.5 + 0.8 * (1 - ORM.r)));
float r = saturate(ORM.g * RoughScale + (n - 0.5) * 0.05); return float3(lerp(r, 0.16 + 0.12 * n, wet * 0.75), wet, saturate(ORM.r));"""
def masters():
    # opaque: baked colour, normal and occlusion/roughness/metal, plus rain wetness
    def surface(name, **props):
        m = M(name, **props); bc = m.tex("BaseColor", "T_Cabin_BaseColor"); nr = m.tex("Normal", "T_Cabin_Normal", normal=True); orm = m.tex("ORM", "T_Cabin_ORM", mask=True); tint = m.vector("Tint", (1, 1, 1, 1)); wet = m.scalar("Wetness", .35); rs = m.scalar("RoughScale", 1.); mt = m.scalar("MetalScale", 1.); wp = m.n("WorldPosition"); wn = m.n("VertexNormalWS")
        c = m.hlsl(SURF, [("ORM", orm, "RGB"), ("Wet", wet, ""), ("RoughScale", rs, ""), ("WP", wp, ""), ("WN", wn, "")]); col = m.hlsl("return BC * Tint.rgb * lerp(1.0, 0.62, S.g);", [("BC", bc, "RGB"), ("Tint", tint, ""), ("S", c, "")])
        m.out(col, "", "BASE_COLOR"); m.out(nr, "RGB", "NORMAL"); m.out(m.hlsl("return S.r;", [("S", c, "")], "CMOT_FLOAT1"), "", "ROUGHNESS"); m.out(m.hlsl("return O.b * K;", [("O", orm, "RGB"), ("K", mt, "")], "CMOT_FLOAT1"), "", "METALLIC"); m.out(orm, "R", "AMBIENT_OCCLUSION"); return m, bc, col, orm
    def opaque():
        m, *_ = surface("MM_Surface"); m.done("NANITE", "INSTANCED_STATIC_MESHES", "SKELETAL_MESH")
    # skin: peat-stained flesh with subsurface scattering
    def skin():
        m, bc, col, orm = surface("MM_Skin", shading_model=unreal.MaterialShadingModel.MSM_SUBSURFACE); m.out(m.hlsl("return float3(0.22, 0.045, 0.02) * (0.35 + C);", [("C", col, "")]), "", "SUBSURFACE_COLOR"); m.out(m.scalar("Density", .82), "", "OPACITY"); m.done("SKELETAL_MESH")
    # car paint: metal flake under a clear coat (mud would dull the coat, but Python may not reach those two outputs)
    def car_paint():
        m, bc, col, orm = surface("MM_CarPaint", shading_model=unreal.MaterialShadingModel.MSM_CLEAR_COAT); wp = m.n("WorldPosition"); clean = m.hlsl("return saturate(1.0 - (O.g - 0.30) * 3.2);", [("O", orm, "RGB")], "CMOT_FLOAT1")
        m.out(clean, "", "CUSTOM_DATA0"); m.out(m.scalar("CoatRoughness", .05), "", "CUSTOM_DATA1"); tc = m.n("TextureCoordinate")
        m.out(m.hlsl("float2 c = floor(UV * 2600.0); float r = frac(sin(dot(c, float2(12.99, 78.23))) * 43758.5); return saturate(0.35 + 0.35 * r) * Cl;", [("UV", tc, ""), ("Cl", clean, "")], "CMOT_FLOAT1"), "", "METALLIC"); m.done("NANITE")
    # leaves: masked, light passes through, normals keep pointing outwards on back faces
    def leaf():
        m = M("MM_Leaf", blend_mode=unreal.BlendMode.BLEND_MASKED, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, two_sided=True, opacity_mask_clip_value=.38, tangent_space_normal=True)
        bc = m.tex("BaseColor", "T_Fern_BaseColor"); nr = m.tex("Normal", "T_Fern_Normal", normal=True); orm = m.tex("ORM", "T_Fern_ORM", mask=True); tint = m.vector("Tint", (1, 1, 1, 1)); wp = m.n("WorldPosition"); ob = m.n("TransformPosition", transform_source_type=enum(unreal.MaterialPositionTransformSource, "TRANSFORMPOSSOURCE_INSTANCE", "TRANSFORMPOSSOURCE_PARTICLE"), transform_type=enum(unreal.MaterialPositionTransformSource, "TRANSFORMPOSSOURCE_WORLD")); m.link(m.n("Constant3Vector", constant=unreal.LinearColor(0, 0, 0, 0)), "", ob, ""); ti = m.n("Time"); sw = m.scalar("Sway", 1.); sg = m.n("TwoSidedSign")
        col = m.hlsl("float v = frac(sin(dot(floor(OP.xy), float2(12.9898, 78.233))) * 43758.5453); return BC * Tint.rgb * lerp(0.72, 1.18, v) * lerp(float3(1.0, 1.0, 1.0), float3(1.12, 0.98, 0.72), frac(v * 7.3) * 0.6);", [("BC", bc, "RGB"), ("OP", ob, ""), ("Tint", tint, "")])
        m.out(col, "", "BASE_COLOR"); m.out(bc, "A", "OPACITY_MASK"); m.out(m.hlsl("return float3(N.xy, N.z * S);", [("N", nr, "RGB"), ("S", sg, "")]), "", "NORMAL"); m.out(m.hlsl("return saturate(O.g * 0.82);", [("O", orm, "RGB")], "CMOT_FLOAT1"), "", "ROUGHNESS"); m.out(m.hlsl("return C * float3(0.55, 0.62, 0.25);", [("C", col, "")]), "", "SUBSURFACE_COLOR"); m.out(orm, "R", "AMBIENT_OCCLUSION")
        m.out(m.hlsl("float h = max(0.0, WP.z - OP.z); float a = T * 0.7 + dot(OP.xy, float2(0.0031, 0.0047)); float gust = 0.55 + 0.45 * sin(T * 0.23 + OP.x * 0.0009); float bend = min(h * h * 0.0000045, 9.0) * gust; float flut = sin(T * 5.1 + dot(WP, float3(0.11, 0.13, 0.17))) * 0.35 * saturate(h / 60.0); return float3(sin(a) * bend * 1.6 + flut, cos(a * 0.83) * bend + flut * 0.7, flut * 0.4) * Sway;", [("WP", wp, ""), ("OP", ob, ""), ("T", ti, ""), ("Sway", sw, "")]), "", "WORLD_POSITION_OFFSET"); m.done("NANITE", "INSTANCED_STATIC_MESHES")
    # flat colour for eyes, teeth, lenses
    def flat():
        m = M("MM_Flat"); m.out(m.vector("Tint", (.5, .5, .5, 1)), "", "BASE_COLOR"); m.out(m.scalar("Roughness", .4), "", "ROUGHNESS"); m.out(m.scalar("Metallic", 0.), "", "METALLIC"); e = m.vector("Glow", (0, 0, 0, 1)); g = m.scalar("GlowNits", 0.); m.out(m.hlsl("return C.rgb * G;", [("C", e, ""), ("G", g, "")]), "", "EMISSIVE_COLOR"); m.done("NANITE", "SKELETAL_MESH", "INSTANCED_STATIC_MESHES")
    for f in (opaque, skin, car_paint, leaf, flat): guard("material " + f.__name__, f)
def terrain():
    guard("material M_Terrain", ground, "M_Terrain", "T_TerrainSplat", (-12000., -12000., 24000., 24000.)); guard("material M_Moor", ground, "M_Moor", "T_MoorSplat", tuple(json.load(open(SRC + "/level.json"))["moor"]["box"]), tint=(1.25, 1.02, .62))
def ground(name, splat, box, tint=(1., 1., 1.)):
    m = M(name); wp = m.n("WorldPosition")
    flat = m.n("ComponentMask", r=True, g=True, b=False, a=False); m.link(*m.plain(wp, ""), flat, "")
    def over(a, by): d = m.n("Divide"); m.link(a, "", d, "A"); m.link(by, "", d, "B"); return d
    off = m.n("Subtract"); m.link(flat, "", off, "A"); m.link(m.n("Constant2Vector", r=box[0], g=box[1]), "", off, "B"); uv = over(off, m.n("Constant2Vector", r=box[2], g=box[3])); sp = m.tex("Splat", splat, uv, mask=True); L = []
    for i, (n, cm) in enumerate((("Litter", 230.), ("Moss", 210.), ("Mud", 260.), ("Path", 240.))):
        u = over(flat, m.n("Constant", r=cm)); L.append((m.tex(n + "Color", "T_Ground%s_BaseColor" % n, u), m.tex(n + "Normal", "T_Ground%s_Normal" % n, u, normal=True), m.tex(n + "ORH", "T_Ground%s_ORH" % n, u, mask=True)))
    H = [("H%d" % i, l[2], "B") for i, l in enumerate(L)]
    # taller grains win, so moss creeps between stones instead of fading over them
    w = m.hlsl("float4 w = float4(saturate(1 - S.r - S.g - S.b), S.r, S.g, S.b); float4 h = float4(H0, H1, H2 * 0.8, H3) * 0.9 + w * 1.6; h *= step(0.02, w); float t = max(max(h.x, h.y), max(h.z, h.w)) - 0.28; h = max(h - t, 0); return h / max(dot(h, 1), 1e-4);", [("S", sp, "RGB")] + H, "CMOT_FLOAT4")
    macro = m.hlsl("float2 p = WP.xy / 900.0; float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); #define HH(a) frac(sin(dot(a, float2(127.1, 311.7))) * 43758.5453)\nreturn lerp(lerp(HH(i), HH(i + float2(1, 0)), f.x), lerp(HH(i + float2(0, 1)), HH(i + 1), f.x), f.y);".replace("#define", "\n#define"), [("WP", wp, "")], "CMOT_FLOAT1")
    wet = m.hlsl("float low = saturate((-104.0 - WP.z) / 34.0); return saturate(low * 0.95 + W.z * 0.65 + W.w * 0.30 * smoothstep(0.45, 0.75, Mc) + 0.18);", [("WP", wp, ""), ("W", w, ""), ("Mc", macro, "")], "CMOT_FLOAT1")
    m.out(m.hlsl("return (C0 * W.x + C1 * W.y * float3(%f, %f, %f) + C2 * W.z + C3 * W.w) * lerp(0.74, 1.16, Mc) * lerp(1.0, 0.42, Wet);" % tint, [("C%d" % i, l[0], "RGB") for i, l in enumerate(L)] + [("W", w, ""), ("Mc", macro, ""), ("Wet", wet, "")]), "", "BASE_COLOR")
    m.out(m.hlsl("float3 n = N0 * W.x + N1 * W.y + N2 * W.z + N3 * W.w; n.xy *= lerp(1.25, 0.55, Wet); return normalize(n);", [("N%d" % i, l[1], "RGB") for i, l in enumerate(L)] + [("W", w, ""), ("Wet", wet, "")]), "", "NORMAL")
    m.out(m.hlsl("float r = R0 * W.x + R1 * W.y + R2 * W.z + R3 * W.w; return saturate(lerp(r, 0.14, Wet * Wet * 0.9));", [("R%d" % i, l[2], "G") for i, l in enumerate(L)] + [("W", w, ""), ("Wet", wet, "")], "CMOT_FLOAT1"), "", "ROUGHNESS"); m.out(m.hlsl("return A0 * W.x + A1 * W.y + A2 * W.z + A3 * W.w;", [("A%d" % i, l[2], "R") for i, l in enumerate(L)] + [("W", w, "")], "CMOT_FLOAT1"), "", "AMBIENT_OCCLUSION"); m.done("NANITE")
def specials():
    def water():
        m = M("M_Water"); wp = m.n("WorldPosition"); t = m.n("Time"); m.out(m.n("Constant3Vector", constant=unreal.LinearColor(.006, .004, .002, 1)), "", "BASE_COLOR"); m.out(m.n("Constant", r=.045), "", "ROUGHNESS"); m.out(m.n("Constant", r=.30), "", "SPECULAR")
        m.out(m.hlsl("float2 p = WP.xy * 0.035; float2 g = 0; float a = 0.5; for (int i = 0; i < 4; i++) { g += a * float2(cos(p.x * 1.7 + T * 0.5 + p.y), sin(p.y * 1.9 - T * 0.4 + p.x * 0.7)); p = p * 1.9 + 3.1; a *= 0.5; } return normalize(float3(g * 0.018, 1));", [("WP", wp, ""), ("T", t, "")]), "", "NORMAL"); m.done("NANITE")
    # smoke, blood mist and dust
    def puff():
        m = M("M_Puff", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, translucency_lighting_mode=enum(unreal.TranslucencyLightingMode, "TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_DIRECTIONAL")); tc = m.n("TextureCoordinate"); m.out(m.hlsl("return T.rgb;", [("T", m.vector("Tint", (.5, .5, .5, 1)), "")]), "", "BASE_COLOR"); m.out(m.n("Constant", r=.95), "", "ROUGHNESS")
        m.out(m.hlsl("float2 p = UV * 2 - 1; float r = length(p); float2 q = p * 2.3 + Seed; float n = 0, a = 0.5; for (int i = 0; i < 4; i++) { n += a * (sin(q.x + sin(q.y * 1.3 + Seed)) * cos(q.y - sin(q.x * 0.9)) * 0.5 + 0.5); q = q * 1.9 + 1.7; a *= 0.5; } return saturate((1 - smoothstep(0.25, 1.0, r + (0.5 - n) * 0.8)) * Op * smoothstep(0.15, 0.7, n));", [("UV", tc, ""), ("Seed", m.scalar("Seed", 0.), ""), ("Op", m.scalar("Opacity", .5), "")], "CMOT_FLOAT1"), "", "OPACITY"); m.done()
    # airborne specks that only show in a beam
    def mote():
        m = M("M_Mote", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True); tc = m.n("TextureCoordinate"); m.out(m.n("Constant3Vector", constant=unreal.LinearColor(.6, .57, .5, 1)), "", "BASE_COLOR"); m.out(m.hlsl("return smoothstep(0.5, 0.1, length(UV - 0.5)) * 0.35;", [("UV", tc, "")], "CMOT_FLOAT1"), "", "OPACITY"); m.done("INSTANCED_STATIC_MESHES")
    def decals():
        for name, col, rough, code in (("M_BloodDecal", (.035, .004, .003, 1), .22, "float2 p = UV * 2 - 1; float a = atan2(p.y, p.x), r = length(p); float s = 0.5 + 0.18 * sin(a * 5 + 1) + 0.12 * sin(a * 11) + 0.08 * sin(a * 23 + 2); float d = 1 - smoothstep(s - 0.08, s, r); float2 c = floor(UV * 14), f = frac(UV * 14) - 0.5; float h = frac(sin(dot(c, float2(12.9, 78.2))) * 43758.5); d = max(d, (1 - smoothstep(h * 0.3, h * 0.3 + 0.08, length(f))) * step(0.72, h) * (1 - smoothstep(0.7, 1, r))); return d * 0.93;"), ("M_BulletDecal", (.02, .014, .009, 1), .9, "float r = length(UV * 2 - 1); return 1 - smoothstep(0.35, 0.95, r + 0.15 * sin(atan2(UV.y - 0.5, UV.x - 0.5) * 9));")):
            m = M(name, material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT); tc = m.n("TextureCoordinate"); m.out(m.n("Constant3Vector", constant=unreal.LinearColor(*col)), "", "BASE_COLOR"); m.out(m.n("Constant", r=rough), "", "ROUGHNESS"); m.out(m.hlsl(code, [("UV", tc, "")], "CMOT_FLOAT1"), "", "OPACITY"); m.done()
    def glass():
        for name, op, tint in (("M_Rover_Glass", .13, (.02, .03, .03, 1)), ("M_Screen", .10, (.01, .02, .015, 1))):
            m = M(name, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=enum(unreal.TranslucencyLightingMode, "TLM_SURFACE_PER_PIXEL_LIGHTING", "TLM_SURFACE")); wp = m.n("WorldPosition"); m.out(m.n("Constant3Vector", constant=unreal.LinearColor(*tint)), "", "BASE_COLOR"); m.out(m.n("Constant", r=.04), "", "ROUGHNESS"); m.out(m.n("Constant", r=op), "", "OPACITY"); m.done()
    for f in (water, puff, mote, decals, glass, lens): guard("material " + f.__name__, f)
LENS = """
#define BF_TAP(u) SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(u, Px * 0.5, 1.0 - Px * 0.5), 14), 14, true).rgb
#define BF_LUM(x) dot(x, float3(0.299, 0.587, 0.114))
#define BF_HASH(p) frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453)
// Px is one output pixel. The view size would be wrong here: it is the size before upscaling.
float asp = Px.y / Px.x; float S = saturate(Strength); float fr = fmod(floor(T * 30.0), 1800.0); float2 c = UV - 0.5; float2 u = float2(1.0 / asp, 1.0) / 1080.0;
// The sensor is read row by row, so a fast turn leans the picture and a shot makes it wobble like jelly.
float2 roll = float2(ShearX, ShearY) * c.y * Strength; roll.x += sin(UV.y * 19.0 + T * 210.0) * 0.007 * Glitch * Strength;
// Wide body-worn lens: barrel distortion that meets the frame at the corners, so no edge is ever smeared. The camera's field of view is set wider to pay for it.
float2 q = float2(c.x * asp, c.y); float r2 = dot(q, q) * 3.16 / (asp * asp); float k = 0.42 * Strength;
float2 d = c * (1.0 + k * r2) / (1.0 + k * 1.04) + roll;
// Water and peat on the cover: each drop bends the picture behind it.
float2 dg = floor(UV * float2(7.0, 4.0)); float2 df = frac(UV * float2(7.0, 4.0)); float dh = BF_HASH(dg + 3.7);
float2 dv = (df - (float2(frac(dh * 17.3), frac(dh * 41.7)) * 0.5 + 0.25)) * float2(1.0, 0.85) / (0.07 + 0.13 * frac(dh * 7.1));
float dl = length(dv); float drop = (1.0 - smoothstep(0.25, 1.0, dl)) * step(0.70, dh) * smoothstep(0.06, 0.25, r2); d -= dv * 0.010 * drop * S;
// Colour fringes grow towards the corners.
float ca = 0.0036 * r2 * Strength; float3 mid = BF_TAP(0.5 + d); float3 col = float3(BF_TAP(0.5 + d * (1.0 + ca)).r, mid.g, BF_TAP(0.5 + d * (1.0 - ca)).b);
float dim = 1.0 - smoothstep(0.02, 0.40, BF_LUM(mid)); float jit = BF_HASH(floor(UV / Px) + fr * float2(1.7, 2.3));
// Small plastic optics are soft, softer still at the edge, and night noise reduction smears what is left.
float3 nb = float3(0.0, 0.0, 0.0); float rad = 1.3 + 3.0 * r2 + 1.5 * dim + 7.0 * drop;
[unroll] for (int i = 0; i < 4; i++) { float a = float(i) * 1.5708 + 0.6; nb += BF_TAP(0.5 + d + float2(cos(a), sin(a)) * rad * u); } nb *= 0.25;
// Brightness around the pixel, for the camera's own local contrast and the glow around what it cannot hold.
float around = 0.0; float peak = 0.0;
[unroll] for (int j = 0; j < 8; j++) { float a2 = (float(j) + jit) * 0.7854; float l2 = BF_LUM(BF_TAP(0.5 + d + float2(cos(a2), sin(a2)) * (9.0 + 26.0 * frac(float(j) * 0.618 + jit)) * u)); around += l2 * 0.125; peak = max(peak, l2); }
float3 glow = float3(0.0, 0.0, 0.0);
[unroll] for (int m = 0; m < 12; m++) { float a3 = float(m) * 2.39996 + jit * 6.2832; float r3 = pow((float(m) + 0.3 + 0.7 * jit) / 12.0, 1.6); float3 s3 = BF_TAP(0.5 + d + float2(cos(a3), sin(a3)) * r3 * 330.0 * u); float h3 = saturate((BF_LUM(s3) - 0.62) / 0.38); glow += s3 * h3 * h3 * (1.0 - 0.8 * r3) * 0.139; }
col = lerp(col, nb, saturate(0.22 + r2 * 0.65 + dim * 0.28 + drop) * S); col += (mid - nb) * 0.62 * S * (1.0 - r2 * 0.7) * (1.0 - dim * 0.6);
// A scuffed plastic cover: bright light hangs in the wipe marks.
float wipe = 0.5 + 0.5 * sin(q.x * 9.0 + sin(q.y * 7.0 + 1.3) * 1.7) * sin(q.y * 11.0 + sin(q.x * 5.0) * 2.1); float3 veil = saturate(glow * (0.10 + 0.20 * wipe + 0.30 * drop) * S); col = 1.0 - (1.0 - saturate(col)) * (1.0 - veil);
// Wide dynamic range: lift dark areas, hold bright ones. It leaves the tell-tale halo along trees and door frames.
col *= lerp(1.0, clamp(pow(max(around, 0.015) / 0.30, -0.20), 0.86, 1.34), 0.75 * S * (1.0 - smoothstep(0.62, 0.92, BF_LUM(col))));
float l = BF_LUM(col); float dark = 1.0 - smoothstep(0.02, 0.45, l);
col += float3(0.035, -0.004, 0.060) * smoothstep(0.60, 0.98, peak) * (1.0 - smoothstep(0.25, 0.75, l)) * (0.35 + r2) * S;
// Sensor: shadows lose colour and gain grain, drifting colour blotches, faint row and column noise. Highlights clip to white.
float2 pix = floor(UV / (u * 1.5)); float grain = BF_HASH(pix + fr * float2(0.71, 1.13)) - 0.5; float column = BF_HASH(float2(floor(UV.x / u.x), 5.1)) - 0.5; float line1 = BF_HASH(float2(floor(UV.y / (u.y * 2.0)), fr)) - 0.5;
float2 b = pix / 12.0 + floor(T * 8.0) * float2(7.31, 3.17); float2 bi = floor(b); float2 bf = frac(b); bf = bf * bf * (3.0 - 2.0 * bf);
float h00 = BF_HASH(bi); float h10 = BF_HASH(bi + float2(1.0, 0.0)); float h01 = BF_HASH(bi + float2(0.0, 1.0)); float h11 = BF_HASH(bi + float2(1.0, 1.0));
float cr = lerp(lerp(h00, h10, bf.x), lerp(h01, h11, bf.x), bf.y) - 0.5; float cb = lerp(lerp(frac(h00 * 57.3), frac(h10 * 57.3), bf.x), lerp(frac(h01 * 57.3), frac(h11 * 57.3), bf.x), bf.y) - 0.5;
col = lerp(col, float3(l, l, l), saturate(0.16 + 0.34 * dark) * S); col += (grain * lerp(0.018, 0.070, dark) + (column * 0.010 + line1 * 0.012) * dark) * Strength; col += float3(cr, -0.35 * (cr + cb), cb) * 0.055 * dark * Strength;
col = lerp(col, float3(l, l * 0.99, l * 0.96), 0.75 * smoothstep(0.72, 0.98, l) * S);
// A muzzle flash is shorter than one read-out, so it lights only the rows that were open at that moment.
float open = smoothstep(Row - 0.06, Row, UV.y) * (1.0 - smoothstep(Row + 0.46, Row + 0.52, UV.y)); col = lerp(lerp(col, pow(saturate(col), float3(1.7, 1.7, 1.7)) * 0.92, saturate(Flash) * S), col, open);
// Automatic white balance never quite settles. Blacks are grey-green, corners fall into the housing.
float wb = 0.5 * (sin(T * 0.23) + sin(T * 0.091 + 1.0)); col = lerp(col, col * float3(0.955 + 0.02 * wb, 1.015, 0.985 - 0.025 * wb) + float3(0.026, 0.032, 0.030) * dark, S);
col *= lerp(1.0, (1.0 - smoothstep(0.16, 1.0, r2) * 0.55) * (1.0 - smoothstep(0.88, 1.06, r2) * 0.85), S);
col = lerp(col, float3(l * 0.9 + 0.05, l * 0.22, l * 0.18), saturate(Damage) * smoothstep(0.05, 0.6, r2) * 0.75); col *= 1.0 - LowHealth * (0.18 + 0.16 * sin(T * 6.6)) * smoothstep(0.02, 0.7, r2) * 1.6;
return saturate(col);
"""
CODEC = """
#define BF_TAP(u) SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(u, Px * 0.5, 1.0 - Px * 0.5), 14), 14, true).rgb
#define BF_LUM(x) dot(x, float3(0.299, 0.587, 0.114))
#define BF_HASH(p) frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453)
// What the recorder's video encoder does: each block keeps a flat tint, a slope, and only the detail that clears a threshold.
float S = saturate(Strength); float B = max(6.0, floor(1.0 / (Px.y * 135.0))); float2 pos = UV / Px; float2 blk = floor(pos / B); float2 f = pos / B - blk - 0.5;
// A hard blow corrupts the stream: groups of blocks show another part of the picture for a moment.
float bad = smoothstep(0.42, 1.0, Glitch) * S; float2 mb = floor(blk / float2(6.0, 2.0)); float tick = fmod(floor(T * 14.0), 1000.0); float hb = BF_HASH(mb + tick * float2(3.1, 1.7));
float2 jump = step(1.0 - 0.26 * bad, hb) * (float2(frac(hb * 91.7), frac(hb * 37.3)) - 0.5) * float2(0.20, 0.05);
float2 o0 = (blk + 0.5) * B * Px + jump; float3 dc = float3(0.0, 0.0, 0.0); float3 gx = dc; float3 gy = dc; float lo = 1.0; float hi = 0.0;
[unroll] for (int y = 0; y < 4; y++) { [unroll] for (int x = 0; x < 4; x++) { float2 o = (float2(float(x), float(y)) + 0.5) * 0.25 - 0.5; float3 s = BF_TAP(o0 + o * B * Px); dc += s; gx += s * o.x; gy += s * o.y; float ls = BF_LUM(s); lo = min(lo, ls); hi = max(hi, ls); } }
dc *= 0.0625; gx *= 0.8; gy *= 0.8;
float3 cur = BF_TAP(UV + jump); float l = BF_LUM(dc); float dark = 1.0 - smoothstep(0.03, 0.42, l);
// Movement and darkness starve the encoder. Quality falls until the next key frame puts it back.
float Q = 0.013 * Strength * (1.0 + 1.5 * saturate(Motion)) * lerp(0.75, 1.55, dark) * (0.85 + 0.35 * frac(T * 0.8)) + 0.0001;
dc = lerp(dc, floor(dc / (Q * 0.5) + 0.5) * Q * 0.5, 0.8); float3 flat1 = dc + gx * f.x + gy * f.y;
float rl = BF_LUM(cur - flat1); float keep = sign(rl) * max(abs(rl) - Q, 0.0); float buzz = (BF_HASH(floor(pos) + tick) - 0.5) * min(hi - lo, 0.35) * 0.10;
// Colour is stored at a quarter of the detail.
float3 tint = (cur - flat1) - float3(rl, rl, rl); float3 coded = flat1 + float3(keep, keep, keep) + tint * 0.45 + float3(buzz, buzz, buzz);
// The encoder also smooths the seams between its blocks.
float seam = smoothstep(0.28, 0.50, max(abs(f.x), abs(f.y)));
return saturate(lerp(cur, coded, (0.88 - 0.38 * seam) * S));
"""
def lens():
    for name, code, order, par in (("M_BodycamLens", LENS, 0, dict(Strength=1., Damage=0., Glitch=0., LowHealth=0., ShearX=0., ShearY=0., Flash=0., Row=0.)), ("M_BodycamCodec", CODEC, 1, dict(Strength=1., Motion=0., Glitch=0.))):
        m = M(name, material_domain=unreal.MaterialDomain.MD_POST_PROCESS); guard("lens stage", lambda: m.m.set_editor_property("blendable_location", enum(unreal.BlendableLocation, "BL_SCENE_COLOR_AFTER_TONEMAPPING", "BL_AFTER_TONEMAPPING"))); guard("lens order", lambda: m.m.set_editor_property("blendable_priority", order))
        uv = m.n("ScreenPosition"); st = m.n("SceneTexture", scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0); t = m.n("Time"); e = m.hlsl(code, [("UV", uv, "ViewportUV"), ("Use", st, "Color"), ("Px", st, "InvSize"), ("T", t, "")] + [(n, m.scalar(n, v), "") for n, v in par.items()]); m.out(e, "", "EMISSIVE_COLOR"); m.done()

def instance(name, parent, tex=None, **params):
    p = "%s/Materials/%s" % (G, name)
    if exists(p): i = EAL.load_asset(p)
    else: i = AT.create_asset(name, G + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, EAL.load_asset("%s/Materials/%s" % (G, parent)))
    if tex:
        for s in ("BaseColor", "Normal", "ORM"):
            q = "%s/Textures/T_%s_%s" % (G, tex, s)
            if exists(q): MEL.set_material_instance_texture_parameter_value(i, s, EAL.load_asset(q))
            else: note("missing texture T_%s_%s" % (tex, s), True)
    for k, v in params.items(): (MEL.set_material_instance_vector_parameter_value if isinstance(v, tuple) else MEL.set_material_instance_scalar_parameter_value)(i, k, unreal.LinearColor(*v) if isinstance(v, tuple) else v)
    MEL.update_material_instance(i); EAL.save_loaded_asset(i); return i
LEAF = {"FirSpray": .55, "Fern": 1., "Grass": 1.3, "Sedge": 1.2, "Weed": .5, "Heath": .5}
FLAT = {"Eyes": dict(Tint=(.40, .36, .27, 1), Roughness=.10), "Teeth": dict(Tint=(.33, .24, .12, 1), Roughness=.22), "Tongue": dict(Tint=(.07, .02, .016, 1), Roughness=.2), "Hair": dict(Tint=(.05, .02, .008, 1), Roughness=.38), "LightLens": dict(Tint=(.7, .75, .8, 1), Roughness=.06, Glow=(1., .97, .9, 1), GlowNits=60.), "Casing": dict(Tint=(.72, .47, .20, 1), Roughness=.24, Metallic=1.), "Hills": dict(Tint=(.045, .040, .024, 1), Roughness=.95), "Lamps": dict(Tint=(.8, .8, .75, 1), Roughness=.08, Glow=(1., .82, .6, 1), GlowNits=140.)}
def materials():
    man = json.load(open(SRC + "/manifest.json")); names = sorted({m for e in man.values() for m in e["materials"]}); made = {"M_Terrain", "M_Moor", "M_Water", "M_Puff", "M_Mote", "M_Rover_Glass", "M_Screen"}; n = 0
    for m in names:
        if m in made: continue
        k = m[2:]; part = k.split("_")[-1]
        if part in FLAT and not exists("%s/Textures/T_%s_BaseColor" % (G, k)): instance(m, "MM_Flat", **FLAT[part])
        elif k in LEAF: instance(m, "MM_Leaf", k, Sway=LEAF[k])
        elif part == "Skin": instance(m, "MM_Skin", k, Wetness=.75)
        elif k == "Rover_Paint": instance(m, "MM_CarPaint", k, Wetness=.15)
        elif k.startswith("Mired"): instance(m, "MM_Surface", k, Wetness=.7, MetalScale=0.)
        else: instance(m, "MM_Surface", k, Wetness=.10 if k in ("Pistol", "Arms", "Rover_Trim", "Computer") else .40)
        n += 1
    note("%d material instances" % n)

# ------------------------------------------------------------------ meshes
NO_FIELD = ("Fern", "Grass", "Sedge", "Heath", "Weed", "FirSmall", "Branch", "Debris", "Card", "Mote", "Water", "Glass", "Screen", "Casing", "Arm_", "Pistol", "Flare", "Stake", "Medkit", "AmmoCase", "Recorder", "Crown", "Steer", "Lamps", "Hills")
def light_shape(name, m):
    """Small, thin, see-through and hand-held things need no distance field, the rough shape that Unreal builds for bounced light."""
    if not any(k in name for k in NO_FIELD): return
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem); b = sub.get_lod_build_settings(m, 0)
    if b.get_editor_property("distance_field_resolution_scale") != 0.: b.set_editor_property("distance_field_resolution_scale", 0.); sub.set_lod_build_settings(m, 0, b)
def meshes():
    with open(SRC + "/manifest.json") as f: man = json.load(f)
    done = 0
    for i, (name, e) in enumerate(sorted(man.items())):
        src = "%s/Meshes/%s.glb" % (SRC, name); folder = "Mired" if e["skeletal"] else "Meshes"; dst = "%s/%s/%s" % (G, folder, name); have = current(src, dst)
        if have and STAMPS.get(dst): done += 1; continue
        progress(7, STEPS, "models, %d of %d (%s)" % (i + 1, len(man), name))
        if not have: guard("import " + name, one_mesh, name, e, folder, dst)
        elif not e["skeletal"]: guard(name + " light shape", lambda: light_shape(name, EAL.load_asset(dst))) # saved by a build that stopped before its stamp
        done += exists(dst); STAMPS[dst] = stamp(src); yield from rest()
    note("%d of %d meshes" % (done, len(man)), done < len(man))
def one_mesh(name, e, folder, dst):
    tmp = "%s/_Import/%s" % (G, name)
    if exists(dst): EAL.delete_asset(dst)
    AT.import_asset_tasks([task("%s/Meshes/%s.glb" % (SRC, name), tmp)]); got = [EAL.load_asset(p) for p in EAL.list_assets(tmp, True)]; kind = unreal.SkeletalMesh if e["skeletal"] else unreal.StaticMesh; ms = [a for a in got if isinstance(a, kind)]
    if not ms: raise RuntimeError("nothing imported")
    m = ms[0]; EAL.rename_loaded_asset(m, dst); m = EAL.load_asset(dst); mat = lambda n: EAL.load_asset("%s/Materials/%s" % (G, n)) if exists("%s/Materials/%s" % (G, n)) else None
    clean = lambda s: str(s).split(".")[0]
    if e["skeletal"]:
        sl = list(m.get_editor_property("materials"))
        for i, s in enumerate(sl):
            q = mat(clean(s.get_editor_property("material_slot_name"))) or (mat(e["materials"][i]) if i < len(e["materials"]) else None)
            if q: s.set_editor_property("material_interface", q)
        m.set_editor_property("materials", sl); v = name[-1]
        for a in got:
            if isinstance(a, unreal.AnimSequence):
                c = next((c for c in ("Idle", "Walk", "Charge", "Attack", "Stagger", "Death", "Rise") if c.lower() in a.get_name().lower()), None)
                if c:
                    q = "%s/Mired/A_Mired_%s_%s" % (G, v, c)
                    if exists(q): EAL.delete_asset(q)
                    EAL.rename_loaded_asset(a, q); EAL.save_asset(q)
                    if a.get_play_length() < .3: note("%s: clip %s is only %.2f s long, it was probably cut short by the glTF import" % (name, c, a.get_play_length()), True)
                else: note("%s: unknown clip %s" % (name, a.get_name()), True)
        miss = [c for c in ("Idle", "Walk", "Charge", "Attack", "Stagger", "Death", "Rise") if not exists("%s/Mired/A_Mired_%s_%s" % (G, v, c))]
        if miss: note("%s: clips missing: %s" % (name, ", ".join(miss)), True)
        h = m.get_bounds().box_extent.z * 2; w = e["max"][2] - e["min"][2]
        if not .7 < h / w < 1.6: note("%s is %.0f cm tall, expected about %.0f" % (name, h, w), True)
    else:
        for i, s in enumerate(m.get_editor_property("static_materials")):
            q = mat(clean(s.get_editor_property("material_slot_name"))) or (mat(e["materials"][min(i, len(e["materials"]) - 1)]))
            if q: m.set_material(i, q)
        b = m.get_bounding_box(); size = [b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z]; want = [y - x for x, y in zip(e["min"], e["max"])]
        if any(abs(a - c) > max(2., .04 * c) for a, c in zip(size, want)): note("%s came in as %s cm, expected %s: check the glTF import scale and axes" % (name, [round(x) for x in size], [round(x) for x in want]), True)
        elif abs(b.min.y - e["min"][1]) > max(3., .05 * want[1]): note("%s looks mirrored: min Y %.0f, expected %.0f" % (name, b.min.y, e["min"][1]), True)
        see = name in ("SM_Card", "SM_Mote", "SM_Rover_Glass", "SM_Computer_Screen", "SM_Casing", "SM_Water")
        def nanite():
            ns = m.get_editor_property("nanite_settings"); ns.set_editor_property("enabled", not see)
            if any(k in name for k in ("Fir", "Fern", "Grass", "Sedge", "Heath", "Weed")): guard("preserve area", lambda: ns.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA))
            else: guard("exact fallback", lambda: setp(ns, fallback_target=unreal.NaniteFallbackTarget.RELATIVE_ERROR, fallback_relative_error=0.))
            m.set_editor_property("nanite_settings", ns)
        guard(name + " light shape", light_shape, name, m)
        guard(name + " Nanite", nanite)
        guard(name + " collision", lambda: m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE))
    EAL.save_asset(dst); left = [p for p in EAL.list_assets(tmp, True)]
    if not e["skeletal"]:
        for p in left:
            if not EAL.find_asset_data(p).is_redirector(): EAL.delete_asset(p) # a redirector would take the moved mesh with it

# ------------------------------------------------------------------ the map
def level():
    L = json.load(open(SRC + "/level.json")); path = G + "/Maps/L_Blackfern"; LE = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); V = unreal.Vector; mesh = lambda n: EAL.load_asset("%s/Meshes/%s" % (G, n)) if n and exists("%s/Meshes/%s" % (G, n)) else None
    # does_asset_exist() refuses maps, so look for the file.
    have = os.path.isfile(os.path.join(ROOT, "Content", "Blackfern", "Maps", "L_Blackfern.umap"))
    if not (LE.load_level(path) if have else LE.new_level(path)): raise RuntimeError("could not %s %s" % ("open" if have else "create", path))
    if have: [EA.destroy_actor(a) for a in EA.get_all_level_actors() if not isinstance(a, unreal.WorldSettings)]
    def spawn(c, p=(0, 0, 0), yaw=0., pitch=0., label=None, roll=0.): a = EA.spawn_actor_from_class(c, V(*p), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)); a.set_actor_label(label or c.__name__); return a
    def static(name, p, yaw=0., s=1., label=None, tags=()):
        m = mesh(name)
        if not m: note("no mesh " + name, True); return None
        a = spawn(unreal.StaticMeshActor, p, yaw, label=label or name[3:]); a.static_mesh_component.set_static_mesh(m); a.set_actor_scale3d(V(s, s, s)) if not isinstance(s, tuple) else a.set_actor_scale3d(V(*s)); a.set_editor_property("tags", [unreal.Name(t) for t in tags]); return a
    def ground_and_water():
        for j in range(4):
            for i in range(4): static("SM_Terrain_%d%d" % (i, j), (0, 0, 0), label="Ground %d%d" % (i, j), tags=("Ground",))
        for n in ("SM_Moor_Near", "SM_Moor_Far"): static(n, (0, 0, 0), label=n[3:], tags=("Ground",))
        a = static("SM_Hills", (0, 0, 0), label="Hills")
        if a: a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        x, y, z, w, h = L["moor"]["loch"]; a = static("SM_Water", (x, y, z), s=(w / 100., h / 100., 1.), label="Loch")
        if a: a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        for i, (x, y, w, h) in enumerate(L["water_boxes"]):
            a = static("SM_Water", (x, y, L["water"]), s=(w / 100., h / 100., 1.), label="Bog water %d" % i)
            if a: a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    def forest():
        F = spawn(unreal.BFForest, label="Forest"); F.clear_layers(); total = 0
        for l in L["layers"]:
            m = mesh(l["mesh"])
            if not m: note("no mesh for layer " + l["name"], True); continue
            T = [unreal.Transform(V(*t[:3]), unreal.Quat(*t[3:7]).rotator(), V(t[7], t[7], t[7])) for t in l["t"]]; total += F.add_layer(l["name"], m, T, l["collide"], True, l["shadow"], l["cull"])
        cyl = EAL.load_asset("/Engine/BasicShapes/Cylinder"); F.add_layer("Trunks", cyl, [unreal.Transform(V(*t[:3]), unreal.Rotator(0, 0, 0), V(t[7], t[7], t[8])) for t in L["trunks"]], True, False, False, 0.); note("%d plants, stones and trees" % total, total < 23000)
        n = L["nav"]; F.set_navigation(n["w"], n["h"], n["cell"], unreal.Vector2D(*n["origin"]), [int(c) for c in n["cost"]]); F.set_spawns([V(*s["pos"]) for s in L["spawns"]], [s["bog"] for s in L["spawns"]])
    def props():
        for p in L["props"]: static(p["mesh"], p["pos"], p["yaw"], p["scale"], p["label"], [t for t, k in (("Wood", p["wood"]), ("Gate", p["gate"])) if k])
    def items():
        kinds = {k: enum(unreal.BFItem, k.upper()) for k in ("Recorder", "Ammo", "Medkit", "Relay", "Extraction", "Computer")}
        for it in L["items"]:
            a = spawn(unreal.BFComputer if it["item"] == "Computer" else unreal.BFInteractable, it["pos"], it["yaw"], label="%s %d" % (it["item"], it["index"])); setp(a, item=kinds[it["item"]], index=it["index"], hold_time=it["hold"], use_radius=it["radius"]); m = mesh(it["mesh"])
            if m: a.get_editor_property("mesh").set_static_mesh(m)
            if it["item"] == "Computer": static("SM_Computer_Screen", it["pos"], it["yaw"], label="Screen glass")
    def car_and_flares():
        car = spawn(unreal.BFCar, L["road"][0], label="Recovery car"); setp(car, road=[V(*p) for p in L["road"]], station_index=L["station"])
        for p in L["flares"]: spawn(unreal.BFFlare, p, label="Flare")
    def blood():
        for b in L["blood"]:
            a = spawn(unreal.DecalActor, b["pos"], 0., -90., "Blood"); a.decal.set_decal_material(EAL.load_asset(G + "/Materials/M_BloodDecal")); a.decal.set_editor_property("decal_size", V(20., b["size"], b["size"]))
    def start_and_menu_camera():
        spawn(unreal.PlayerStart, [L["start"]["pos"][0], L["start"]["pos"][1], L["start"]["pos"][2] + 95.], L["start"]["yaw"]); c = spawn(unreal.CameraActor, L["menu"]["pos"], L["menu"]["yaw"], L["menu"]["pitch"], "MenuCam"); c.set_editor_property("tags", [unreal.Name("MenuCam")]); setp(c.camera_component, field_of_view=85.5, constrain_aspect_ratio=False)
    def edges():
        bx, by, bw, bh = L["moor"]["box"]; mx, my = bx + bw / 2, (by - 11500) / 2
        # The edge of the search area, with a gap in the north that only opens when the car breaks the barrier; then the edge of the moor.
        for i, (x, y, sx, sy, tag) in enumerate(((0, 11500, 240, 2, ""), (-6700, -11500, 106, 2, ""), (5950, -11500, 121, 2, ""), (-750, -11500, 13, 2, "Gate"), (11500, 0, 2, 240, ""), (-11500, 0, 2, 240, ""), (bx + 1500, my, 2, (by - 11500) / -100, ""), (bx + bw - 1500, my, 2, (by - 11500) / -100, ""), (mx, by + 9000, bw / 100, 2, ""))):
            a = spawn(unreal.StaticMeshActor, (x, y, 1000), label="Edge %d" % i); a.static_mesh_component.set_static_mesh(EAL.load_asset("/Engine/BasicShapes/Cube")); a.set_actor_scale3d(V(sx, sy, 60)); a.set_actor_hidden_in_game(True); a.static_mesh_component.set_visibility(False)
            if tag: a.set_editor_property("tags", [unreal.Name(tag)])
    # Every part is guarded, so a problem in one of them leaves a map that still has the others.
    for f in (ground_and_water, forest, props, items, car_and_flares, blood, start_and_menu_camera, edges): guard("map, " + f.__name__.replace("_", " "), f)
    guard("map, lights", lights, L, spawn)
    if LE.save_current_level(): note("map saved: " + path)
    else: raise RuntimeError("it could not be saved")
def lights(L, spawn):
    mv = unreal.ComponentMobility.MOVABLE
    moon = spawn(unreal.DirectionalLight, (0, 0, 3000), 128., -33., "Moon"); c = moon.light_component; c.set_mobility(mv); setp(c, intensity=1.6, light_color=unreal.Color(r=214, g=226, b=255, a=255), light_source_angle=.6, atmosphere_sun_light=True, atmosphere_sun_light_index=1, volumetric_scattering_intensity=1.2, contact_shadow_length=.04)
    # The sun waits under the horizon and comes up as you drive out: ABFGameMode turns whatever light is tagged Sun.
    sun = spawn(unreal.DirectionalLight, (0, 0, 3200), L["moor"]["sun_yaw"] + 180., 15., "Sun"); sun.set_editor_property("tags", [unreal.Name("Sun")]); c = sun.light_component; c.set_mobility(mv); setp(c, intensity=1500., light_color=unreal.Color(r=255, g=244, b=230, a=255), light_source_angle=.53, atmosphere_sun_light=True, atmosphere_sun_light_index=0, volumetric_scattering_intensity=1.6, contact_shadow_length=.03); guard("sun shadows", setp, c, dynamic_shadow_distance_movable_light=16000.)
    s = spawn(unreal.SkyLight, (0, 0, 500), label="Night sky"); c = s.light_component; c.set_mobility(mv); setp(c, real_time_capture=True, intensity=1.); spawn(unreal.SkyAtmosphere, label="Atmosphere")
    guard("clouds", spawn, unreal.VolumetricCloud, label="Clouds"); f = spawn(unreal.ExponentialHeightFog, (0, 0, -160), label="Ground fog"); c = f.component; setp(c, fog_density=.045, fog_height_falloff=.22, enable_volumetric_fog=True, volumetric_fog_scattering_distribution=.35, volumetric_fog_extinction_scale=1.25, volumetric_fog_distance=9000., fog_inscattering_luminance=unreal.LinearColor(.0009, .0012, .0016, 1), start_distance=0.)
    p = spawn(unreal.PostProcessVolume, label="Grade"); setp(p, unbound=True); q = p.get_editor_property("settings")
    for k, v in dict(auto_exposure_min_brightness=-1.5, auto_exposure_max_brightness=10., lumen_scene_lighting_quality=1.5, lumen_final_gather_quality=1.5, lumen_reflection_quality=1.5, lumen_max_trace_distance=12000., film_toe=.62, film_slope=.92, film_shoulder=.30, film_white_clip=.02, bloom_intensity=.8).items(): setp(q, **{"override_" + k: True, k: v})
    p.set_editor_property("settings", q)
    for i, l in enumerate(L["lights"]):
        a = spawn(unreal.SpotLight if l["kind"] == "spot" else unreal.PointLight, l["pos"], l.get("rot", [0, 0, 0])[1], l.get("rot", [0, 0, 0])[0], "Lamp %d" % i); c = a.light_component; c.set_mobility(mv); setp(c, intensity_units=unreal.LightUnits.LUMENS, intensity=l["lumens"], attenuation_radius=l["radius"], light_color=unreal.Color(**dict(zip("rgb", [int(255 * v ** .45) for v in l["color"]])), a=255), volumetric_scattering_intensity=1.5)
        if l.get("station"): a.set_editor_property("tags", [unreal.Name("StationPower")])
        if l["kind"] == "spot": setp(c, inner_cone_angle=l["inner"], outer_cone_angle=l["outer"])
ORDER = (("textures", textures), ("sounds", sounds), ("materials", masters), ("terrain material", terrain), ("special materials", specials), ("material instances", materials), ("models", meshes), ("map", level)); STEPS = len(ORDER)
def build(quiet):
    """The whole build. Every yield hands over to the editor until its background work is done."""
    REPORT.clear(); STAMPS.clear()
    if hasattr(unreal, "BFForest"):
        try:
            with open(os.path.join(SAVED, "BlackfernImported.json"), encoding="utf-8") as f: STAMPS.update(json.load(f))
        except (OSError, ValueError): pass
        for i, (name, f) in enumerate(ORDER):
            progress(i + 1, STEPS, name)
            try:
                g = f()
                if hasattr(g, "__next__"): yield from g
            except Exception as x: trouble(name, x)
            yield from rest()
    else: note("the C++ module is not loaded: compile the project first", True)
    bad = sum(r.startswith("PROBLEM") for r in REPORT); write("BlackfernBuildReport.txt", "\n".join(REPORT) + "\n")
    if not quiet: unreal.EditorDialog.show_message("Blackfern", "Finished with %d problem(s). Details: Saved/BlackfernBuildReport.txt" % bad, unreal.AppMsgType.OK)

# ------------------------------------------------------------------ running it between editor frames
RUN = globals().get("RUN") or {"work": None} # survives a reload of this file
PATIENCE = 600. # seconds without any headway before the build goes on without waiting
def busy():
    """True while the build should wait. Shows what is left."""
    n = pending(); now = time.time()
    RUN["stuck"] = min(RUN["stuck"], n)
    if n <= RUN["stuck"]: return False # done, apart from tasks that already proved to be stuck
    if RUN["least"] is None or n < RUN["least"]: RUN.update(least=n, since=now)
    if now - RUN["shown"] > 1.: RUN["shown"] = now; k = list(NOW); progress(*k, more="; %d background tasks left" % n)
    if now - RUN["since"] < PATIENCE: return True
    unreal.log_warning("Blackfern: %d background tasks do not get done, going on without them" % n); RUN["stuck"] = n; return False
def tick(_dt=0.):
    """One frame. Unreal also draws frames while an import is running, so this can be called while it is still at work."""
    if RUN["inside"] or not RUN["work"]: return
    RUN["inside"] = True
    try:
        if busy(): return
        RUN.update(least=None, since=time.time()); next(RUN["work"])
    except StopIteration: finish()
    except Exception as x: trouble("build", x); unreal.log_error(traceback.format_exc()); finish()
    finally: RUN["inside"] = False
def finish():
    RUN["work"] = None; unreal.unregister_slate_post_tick_callback(RUN["handle"])
    if RUN["done"]: RUN["done"]()
def main(quiet=False, done=None):
    """quiet: started by Blackfern.exe, which reads the report itself. done is called when everything is saved."""
    if RUN["work"]: unreal.log_warning("Blackfern is already being built"); return
    RUN.update(work=build(quiet), inside=False, least=None, since=time.time(), shown=0., stuck=0, done=done); RUN["handle"] = unreal.register_slate_post_tick_callback(tick)
if __name__ == "__main__": main()
