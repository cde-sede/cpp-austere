"""Extract every builtin clang defines, from tablegen output and .def X-macro files.

usage: extract_clang_src.py <llvm-project> <tblgen-build-dir> <out.tsv>
Columns: name, target, theme, feature, header, langs, prototype, source
"""
import os, re, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from themes import classify

LLVM, BUILD, OUT = sys.argv[1:4]
INC = os.path.join(BUILD, "tools/clang/include/clang/Basic")
DEF = os.path.join(LLVM, "clang/include/clang/Basic")

# (file, section macro, prefix, target, theme-family)
INC_TABLES = [
    ("Builtins.inc", "GET_BUILTIN_INFOS", "", "generic", None),
    ("BuiltinsAArch64.inc", "GET_BUILTIN_INFOS", "", "aarch64", ""),
    ("BuiltinsAArch64.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_arm_", "aarch64", ""),
    ("arm_neon.inc", "GET_NEON_BUILTIN_INFOS", "__builtin_neon_", "arm_neon", "neon"),
    ("arm_fp16.inc", "GET_NEON_BUILTIN_INFOS", "__builtin_neon_", "arm_neon", "fp16"),
    ("arm_sve_builtins.inc", "GET_SVE_BUILTIN_INFOS", "__builtin_sve_", "aarch64", "sve"),
    ("arm_sme_builtins.inc", "GET_SME_BUILTIN_INFOS", "__builtin_sme_", "aarch64", "sme"),
    ("arm_mve_builtins.inc", "GET_MVE_BUILTIN_INFOS", "__builtin_arm_mve_", "arm", "mve"),
    ("arm_cde_builtins.inc", "GET_CDE_BUILTIN_INFOS", "__builtin_arm_cde_", "arm", "cde"),
    ("BuiltinsARM.inc", "GET_BUILTIN_INFOS", "", "arm", ""),
    ("BuiltinsARM.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_arm_", "arm", ""),
    ("BuiltinsAMDGPU.inc", "GET_BUILTIN_INFOS", "", "amdgpu", ""),
    ("BuiltinsAVR.inc", "GET_BUILTIN_INFOS", "", "avr", ""),
    ("BuiltinsBPF.inc", "GET_BUILTIN_INFOS", "", "bpf", ""),
    ("BuiltinsDirectX.inc", "GET_BUILTIN_INFOS", "", "directx", ""),
    ("BuiltinsHexagon.inc", "GET_BUILTIN_INFOS", "", "hexagon", ""),
    ("BuiltinsHexagon.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_HEXAGON_", "hexagon", ""),
    ("BuiltinsNVPTX.inc", "GET_BUILTIN_INFOS", "", "nvptx", ""),
    ("BuiltinsRISCV.inc", "GET_BUILTIN_INFOS", "", "riscv", ""),
    ("riscv_vector_builtins.inc", "GET_RISCVV_BUILTIN_INFOS", "__builtin_rvv_", "riscv", "rvv"),
    ("riscv_sifive_vector_builtins.inc", "GET_RISCVV_BUILTIN_INFOS", "__builtin_rvv_", "riscv", "rvv-sifive"),
    ("riscv_andes_vector_builtins.inc", "GET_RISCVV_BUILTIN_INFOS", "__builtin_rvv_", "riscv", "rvv-andes"),
    ("BuiltinsSPIRVCommon.inc", "GET_BUILTIN_INFOS", "", "spirv", "common"),
    ("BuiltinsSPIRVVK.inc", "GET_BUILTIN_INFOS", "", "spirv", "vulkan"),
    ("BuiltinsSPIRVCL.inc", "GET_BUILTIN_INFOS", "", "spirv", "opencl"),
    ("BuiltinsSystemZ.inc", "GET_BUILTIN_INFOS", "", "systemz", ""),
    ("BuiltinsSystemZ.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_s390_", "systemz", ""),
    ("BuiltinsZOS.inc", "GET_BUILTIN_INFOS", "", "systemz", "zos"),
    ("BuiltinsX86.inc", "GET_BUILTIN_INFOS", "", "x86", ""),
    ("BuiltinsX86.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_ia32_", "x86", ""),
    ("BuiltinsX86_64.inc", "GET_BUILTIN_INFOS", "", "x86", "x86_64"),
    ("BuiltinsX86_64.inc", "GET_BUILTIN_PREFIXED_INFOS", "__builtin_ia32_", "x86", "x86_64"),
]

DEF_TABLES = [
    ("BuiltinsAArch64NeonSVEBridge.def", "aarch64", "sve-neon-bridge"),
    ("BuiltinsLoongArchBase.def", "loongarch", ""),
    ("BuiltinsLoongArchLSX.def", "loongarch", "lsx"),
    ("BuiltinsLoongArchLASX.def", "loongarch", "lasx"),
    ("BuiltinsMips.def", "mips", ""),
    ("BuiltinsPPC.def", "ppc", ""),
    ("BuiltinsVE.def", "ve", ""),
    ("BuiltinsWebAssembly.def", "webassembly", ""),
    ("BuiltinsXCore.def", "xcore", ""),
]

FIELD = r"(?:\d+ /\* (.*?) \*/|(\d+))"
INFO = re.compile(
    r"StrOffsets\{" + FIELD + r", " + FIELD + r", " + FIELD + r"(?:, " + FIELD + r")?\}"
    r"(?:, HeaderDesc::(\w+), ([^}]*?))?\}"
)

rows = []


def target_theme(family, feature):
    atoms = re.findall(r"[\w.\-]+", feature)
    feature = atoms[0] if atoms else "base"
    if not family:
        return feature
    return family + "/" + feature


def parse_inc(fname, section, prefix, target, family):
    text = open(os.path.join(INC, fname), encoding="utf-8").read()
    m = re.search(r"#ifdef " + section + r"\n(.*?)#endif // " + section, text, re.S)
    body = m.group(1) if m else ""
    n = 0
    for line in body.splitlines():
        im = INFO.search(line)
        if not im:
            continue
        g = im.groups()
        name = prefix + (g[0] or "")
        proto = g[2] or ""
        feature = g[6] or ""
        header = g[8] or ""
        langs = (g[9] or "").strip()
        if family is None:
            theme = classify(name, header, langs) or "misc"
        else:
            theme = target_theme(family, feature)
        rows.append((name, target, theme, feature, header, langs, proto, fname + ":" + section))
        n += 1
    if n == 0:
        print("warning: no entries in", fname, section, file=sys.stderr)


def parse_def(fname, target, family):
    wrapper = (
        '#define BUILTIN(ID, TYPE, ATTRS) @@ ID | TYPE | ATTRS | "" @@\n'
        "#define TARGET_BUILTIN(ID, TYPE, ATTRS, FEATURE) @@ ID | TYPE | ATTRS | FEATURE @@\n"
        '#define LIBBUILTIN(ID, TYPE, ATTRS, HEADER, LANGS) @@ ID | TYPE | ATTRS | "" @@\n'
        "#define TARGET_HEADER_BUILTIN(ID, TYPE, ATTRS, HEADER, LANGS, FEATURE) @@ ID | TYPE | ATTRS | FEATURE @@\n"
        "#define GET_SVE_BUILTINS\n"
        '#include "clang/Basic/' + fname + '"\n'
    )
    with tempfile.NamedTemporaryFile("w", suffix=".c", delete=False) as f:
        f.write(wrapper)
        path = f.name
    out = subprocess.run(
        ["clang", "-E", "-P", "-x", "c", "-I", os.path.join(LLVM, "clang/include"), path],
        capture_output=True, text=True, check=True,
    ).stdout
    os.unlink(path)
    n = 0
    for m in re.finditer(r"@@(.*?)@@", out, re.S):
        parts = [p.strip() for p in m.group(1).split("|")]
        name = parts[0]
        proto = parts[1].strip('"')
        feature = "".join(re.findall(r'"([^"]*)"', parts[3])) if len(parts) > 3 else ""
        rows.append((name, target, target_theme(family, feature), feature, "", "", proto, fname))
        n += 1
    if n == 0:
        print("warning: no entries in", fname, file=sys.stderr)


def parse_keywords():
    tk = open(os.path.join(DEF, "TokenKinds.def"), encoding="utf-8").read()
    for name, keys in re.findall(r"^KEYWORD\((__builtin_\w+)\s*,\s*([^)]*)\)", tk, re.M):
        rows.append((name, "generic", classify(name) or "language", "", "", keys.strip(), "", "TokenKinds.def:KEYWORD"))
    traits = open(os.path.join(INC, "BuiltinTraits.inc"), encoding="utf-8").read()
    for kind, name, keys in re.findall(r"^(\w+)\((\w+),\s*\w+,\s*([^)]*)\)", traits, re.M):
        if kind == "ALIAS" or not name.startswith("__"):
            continue
        rows.append((name, "generic", "type_traits", "", "", keys.strip(), "", "BuiltinTraits.inc:" + kind))
    for name, keys in re.findall(r"^ALIAS\(\"(__\w+)\",\s*\w+,\s*([^)]*)\)", traits, re.M):
        rows.append((name, "generic", "type_traits", "", "", keys.strip(), "", "BuiltinTraits.inc:ALIAS"))
    tmpl = open(os.path.join(INC, "BuiltinTemplates.inc"), encoding="utf-8").read()
    for name in sorted(set(re.findall(r"\b(__\w+)\b", tmpl))):
        if name.startswith(("__builtin", "__make_integer_seq", "__type_pack_element", "__hlsl")):
            rows.append((name, "generic", "type_traits", "", "", "", "", "BuiltinTemplates.inc"))


for t in INC_TABLES:
    parse_inc(*t)
for t in DEF_TABLES:
    parse_def(*t)
parse_keywords()

lib_theme = {}
for r in rows:
    if r[1] == "generic" and r[4] not in ("", "NO_HEADER"):
        lib_theme.setdefault(r[0], r[2])
fixed = []
for r in rows:
    if r[1] == "generic" and r[2] == "misc" and r[0].startswith("__builtin_"):
        base = r[0][len("__builtin_"):]
        for cand in (base, re.sub(r"(f16|f128|f32x|f64x|f32|f64|bf16)$", "", base)):
            if cand in lib_theme or cand + "f" in lib_theme:
                r = (r[0], r[1], lib_theme.get(cand) or lib_theme[cand + "f"]) + r[3:]
                break
    fixed.append(r)

seen = set()
with open(OUT, "w") as f:
    f.write("name\ttarget\ttheme\tfeature\theader\tlangs\tprototype\tsource\n")
    for r in sorted(fixed, key=lambda r: (r[1], r[2], r[0])):
        key = (r[0], r[1])
        if key in seen:
            continue
        seen.add(key)
        f.write("\t".join(x.replace("\t", " ") for x in r) + "\n")
print(len(seen), "unique (name, target) rows")
