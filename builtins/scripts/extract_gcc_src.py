"""Extract every builtin GCC defines, from its source tree.

usage: extract_gcc_src.py <gcc-checkout> <work-dir> <out.tsv>
Columns: name, target, theme, feature, header, langs, prototype, source

Generic builtins: gcc/builtins.def (and the .def files it includes) expanded by the C
preprocessor with DEF_BUILTIN redefined; theme = the file's "Category:" section.
Front-end builtins: c-family reswords, cp/cp-trait.def, __builtin_ literals in c-family/ and cp/.
Target builtins: each config/<arch> builtin source preprocessed with its own macros
(missing headers replaced by empty stubs), adjacent string literals joined, names harvested.
"""
import os, re, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from themes import classify

GCC, WORK, OUT = sys.argv[1:4]
G = os.path.join(GCC, "gcc")
STUBS = os.path.join(WORK, "stubs")
os.makedirs(STUBS, exist_ok=True)
rows = []

LIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
JOIN = re.compile(r'"((?:[^"\\\n]|\\.)*)"(\s*)"')


def join_literals(text):
    prev = None
    while prev != text:
        prev = text
        text = JOIN.sub(lambda m: '"' + m.group(1), text)
    return text


def cpp(path, includes, defines=(), extra_src=""):
    """Preprocess with stubs for headers that are not found; keep line markers."""
    src = path
    if extra_src:
        src = os.path.join(WORK, "wrapper_" + os.path.basename(path) + ".cc")
        with open(src, "w") as f:
            f.write(extra_src)
    for _ in range(400):
        cmd = ["cpp", "-x", "c++", "-std=gnu++17", "-w", "-nostdinc", "-I", STUBS]
        for i in includes:
            cmd += ["-I", i]
        for d in defines:
            cmd += ["-D" + d]
        r = subprocess.run(cmd + [src], capture_output=True, text=True)
        missing = re.findall(r"fatal error: ([^:]+): No such file or directory", r.stderr)
        if not missing:
            return r.stdout
        stub = os.path.join(STUBS, missing[0].strip())
        os.makedirs(os.path.dirname(stub), exist_ok=True)
        open(stub, "w").close()
    raise RuntimeError("too many missing headers for " + path)


# A. builtins.def --------------------------------------------------------------
CATEGORY_THEME = {
    "math builtins": "libc/math",
    "_Complex math builtins": "libc/complex",
    "string/memory builtins": "libc/string",
    "stdio builtins": "libc/stdio",
    "ctype builtins": "libc/ctype",
    "wctype builtins": "libc/wctype",
    "integer overflow checking builtins": "arith/overflow",
    "miscellaneous builtins": None,
}
FILE_THEME = {
    "sync-builtins.def": None,
    "omp-builtins.def": "openmp",
    "gtm-builtins.def": "transactional_memory",
    "sanitizer.def": "sanitizer",
    "coroutine-builtins.def": "coroutine",
}


DEF_HOOK = (
    "#define DEF_BUILTIN(ENUM, NAME, CLASS, TYPE, LIBTYPE, BOTH_P, FALLBACK_P, NONANSI_P, ATTRS, IMPLICIT, COND) "
    "@@ NAME | BOTH_P | ENUM | CLASS @@\n"
)


def harvest_def_builtins(label, source, theme, wrapper):
    out = join_literals(cpp(os.path.join(WORK, label + ".cc"), [G], extra_src=wrapper))
    for m in re.finditer(r"@@(.*?)@@", out, re.S):
        name_part, both, enum, cls = [p.strip() for p in m.group(1).split("|")]
        lit = LIT.search(name_part)
        if not lit:
            continue
        name = lit.group(1)
        if not re.fullmatch(r"[A-Za-z_]\w*", name):
            continue
        t = theme or classify(name) or "misc"
        src = source + ":" + enum
        rows.append((name, "generic", t, "", "", "", "", src))
        if both == "true" and name.startswith("__builtin_"):
            rows.append((name[len("__builtin_"):], "generic", t, "", "", "", "", src + " (library name)"))


def generic():
    text = open(os.path.join(G, "builtins.def"), encoding="utf-8").read()
    marks = list(re.finditer(r"/\* Category: (.*?)\.\s*\*/", text))
    preamble = text[: marks[0].start()]
    tail_inc = text.find('#include "sync-builtins.def"')
    for i, m in enumerate(marks):
        end = marks[i + 1].start() if i + 1 < len(marks) else tail_inc
        chunk = text[m.start():end]
        label = "builtins_" + re.sub(r"\W+", "_", m.group(1))
        harvest_def_builtins(label, "builtins.def[" + m.group(1) + "]", CATEGORY_THEME.get(m.group(1)),
                             DEF_HOOK + preamble + chunk)
    for inc in re.findall(r'#include "([\w-]+\.def)"', text[tail_inc:]):
        harvest_def_builtins("inc_" + inc.replace("-", "_").replace(".", "_"), inc, FILE_THEME.get(inc),
                             DEF_HOOK + preamble + '#include "' + inc + '"\n')


# B. front ends ----------------------------------------------------------------
def front_ends():
    cc = open(os.path.join(G, "c-family/c-common.cc"), encoding="utf-8").read()
    table = cc[cc.find("c_common_reswords[]"):]
    table = table[: table.find("};")]
    for name, rid, flags in re.findall(r'\{\s*"(__\w+)",\s*(RID_\w+),\s*([^}]*)\}', table):
        if name.startswith("__builtin_") or rid.startswith(("RID_BUILTIN", "RID_CHOOSE", "RID_TYPES_COMPAT", "RID_OFFSETOF", "RID_VA_ARG", "RID_HAS_")):
            rows.append((name, "generic", classify(name) or "language", "", "", flags.strip(), "", "c-family/c-common.cc:" + rid))
    trait = open(os.path.join(G, "cp/cp-trait.def"), encoding="utf-8").read()
    for kind, name in re.findall(r'^(DEFTRAIT_\w+)\s*\(\s*\w+\s*,\s*"(\w+)"', trait, re.M):
        rows.append((name, "generic", "type_traits", "", "", "c++", "", "cp/cp-trait.def:" + kind))
    known = {r[0] for r in rows}
    for sub in ("c-family", "cp"):
        d = os.path.join(G, sub)
        for fn in sorted(os.listdir(d)):
            if not fn.endswith((".cc", ".def", ".h")):
                continue
            text = open(os.path.join(d, fn), encoding="utf-8", errors="replace").read()
            text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
            for name in set(re.findall(r'"(__builtin_\w+)"', text)):
                if name in known or name.endswith(("_list", "_type", "_t")):
                    continue
                known.add(name)
                rows.append((name, "generic", classify(name) or "language", "", "", "", "", sub + "/" + fn))


generic()
front_ends()

if __name__ == "__main__" and os.environ.get("GCC_GENERIC_ONLY"):
    with open(OUT, "w") as f:
        f.write("name\ttarget\ttheme\tfeature\theader\tlangs\tprototype\tsource\n")
        for r in rows:
            f.write("\t".join(r) + "\n")
    print(len(rows))
    sys.exit(0)


# C. targets: self-preprocess and harvest ----------------------------------------
CONFIG = os.path.join(G, "config")
REGISTER = re.compile(r'\b\w*(?:builtin|BUILTIN|intrinsic)\w*\s*\(\s*\(?\s*"(__\w+)"')


def preprocessed(arch, fn):
    path = os.path.join(CONFIG, arch, fn)
    out = cpp(path, [os.path.join(CONFIG, arch), G, os.path.join(GCC, "include")])
    return join_literals(re.sub(r"^#.*$", "", out, flags=re.M))


def harvest_target(arch):
    names = {}
    d = os.path.join(CONFIG, arch)
    for fn in sorted(os.listdir(d)):
        if not fn.endswith(".cc"):
            continue
        raw = open(os.path.join(d, fn), encoding="utf-8", errors="replace").read()
        if "builtin" not in raw:
            continue
        try:
            text = preprocessed(arch, fn)
        except Exception as e:
            print("warning:", arch, fn, e, file=sys.stderr)
            continue
        for name in re.findall(r'"(__builtin_\w+)"', text):
            names.setdefault(name, fn)
        for name in REGISTER.findall(text):
            names.setdefault(name, fn)
    return names


def table_entries(text, array):
    m = re.search(r"\b" + re.escape(array) + r"\s*\[[^\]]*\]\s*=\s*\{", text)
    if not m:
        return []
    i, depth, start, entries = m.end(), 1, None, []
    while i < len(text) and depth:
        c = text[i]
        if c == "{":
            depth += 1
            if depth == 2:
                start = i
        elif c == "}":
            depth -= 1
            if depth == 1 and start is not None:
                entries.append(text[start + 1:i])
                start = None
        i += 1
    return entries


def qualifier_arrays(text, suffix="_qualifiers"):
    out = {}
    for name, body in re.findall(r"(\w+" + suffix + r")\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", text):
        out[name] = [q.strip() for q in body.split(",") if q.strip()]
    return out


def signature(quals):
    if not quals:
        return ""
    n = len(quals) - 1 if "void" in quals[0] else len(quals)
    off = 1 if "void" in quals[0] else 0
    sig = ""
    for j in range(n):
        q = quals[j + off]
        sig += "u" if "unsigned" in q else "p" if "poly" in q else "s"
    return sig if ("u" in sig or "p" in sig) else ""


def simd_table_names(text, array, prefix, quals):
    names = []
    for e in table_entries(text, array):
        lit = LIT.search(e)
        if not lit:
            continue
        qa = re.search(r"\(\s*(\w+_qualifiers)\s*\)|\b(\w+_qualifiers)\b", e)
        sig = signature(quals.get(qa.group(1) or qa.group(2), [])) if qa else ""
        names.append(prefix + lit.group(1) + ("_" + sig if sig else ""))
    return names


TARGET_NAME = {"i386": "x86", "rs6000": "ppc", "gcn": "amdgcn", "s390": "systemz"}
GUARD = [
    re.compile(r"\bOPTION_MASK_ISA2?_(\w+)"),
    re.compile(r"\b(?:mips|loongarch|riscv)_builtin_avail_(\w+)"),
    re.compile(r"\bAVAIL\s*\(\s*(\w+)"),
    re.compile(r"\bB_(VX\w*|HTM|NNPA\w*|ARCH\w*|DEP|INT|INT_OP)\b"),
    re.compile(r"\bisa_bit_(\w+)"),
    re.compile(r"\bTARGET_(\w+)"),
]
NOT_FUNCTION = {"__builtin_va_alist", "__builtin_ms_va_list", "__builtin_sysv_va_list", "__pixel",
                "__builtin_va_list", "__builtin_altivec_predicate"}
ARCH_PREFIX = re.compile(r"^__builtin_(ia32|aarch64|arm|neon|mve|mips|loongarch|riscv|rx|arc|avr|bfin|c6x|nds32|nvptx|gcn|alpha|sh|xtensa|s390|bpf)_")


def guard_theme(line):
    feats = []
    for rx in GUARD:
        for m in rx.finditer(line):
            f = m.group(1).lower()
            if f not in feats:
                feats.append(f)
    return feats


def prefix_theme(name):
    m = ARCH_PREFIX.match(name)
    rest = name[m.end():] if m else name[len("__builtin_"):] if name.startswith("__builtin_") else name
    sub = re.match(r"([a-z]+\d*)_", rest)
    return sub.group(1) if (not m and sub) else "base"


def type_names(raw):
    return set(re.findall(r'register_builtin_type\s*\([^;]*?"(__\w+)"', raw, re.S)) | \
        set(re.findall(r'add_builtin_type\s*\(\s*"(__\w+)"', raw))


LOWERCASED_AT_RUNTIME = {"arc", "avr"}


def add_target(name, arch, theme, feature, source):
    if arch in LOWERCASED_AT_RUNTIME:
        name = name.lower()
    rows.append((name, TARGET_NAME.get(arch, arch), theme, feature, "", "", "", source))


def harvest_target_rows(arch, generic_names):
    d = os.path.join(CONFIG, arch)
    seen = set()
    for fn in sorted(os.listdir(d)):
        if not fn.endswith(".cc"):
            continue
        raw = open(os.path.join(d, fn), encoding="utf-8", errors="replace").read()
        if "builtin" not in raw:
            continue
        try:
            text = preprocessed(arch, fn)
        except Exception as e:
            print("warning:", arch, fn, e, file=sys.stderr)
            continue
        skip = type_names(raw) | NOT_FUNCTION
        for line in text.splitlines():
            found = re.findall(r'"(__builtin_\w+)"', line) + REGISTER.findall(line)
            if not found:
                continue
            feats = guard_theme(line)
            for name in found:
                if name in seen or name in skip or name in generic_names or name.endswith("__"):
                    continue
                if re.fullmatch(r"__builtin_neon_[a-z]+\d*", name) and arch == "arm":
                    continue
                seen.add(name)
                theme = feats[0] if feats else prefix_theme(name)
                add_target(name, arch, theme, ",".join(feats), arch + "/" + fn)
    return seen


def simd_tables(arch, fn, tables):
    text = preprocessed(arch, fn)
    quals = qualifier_arrays(text)
    out = set()
    for array, prefix, theme, suffix in tables:
        for e in table_entries(text, array):
            lit = LIT.search(e)
            if not lit:
                continue
            sig = ""
            if suffix:
                qa = re.search(r"\b(\w+_qualifiers)\b", e)
                sig = signature(quals.get(qa.group(1), [])) if qa else ""
            name = prefix + lit.group(1) + ("_" + sig if sig else "")
            out.add(name)
            add_target(name, arch, theme, "", arch + "/" + fn + ":" + array)
    return out


def runtime_base_names(arch, deffile, macro_re, prefix, theme):
    path = os.path.join(CONFIG, arch, deffile)
    if not os.path.exists(path):
        return
    text = open(path, encoding="utf-8").read()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"^\s*#\s*define.*?(?<!\\)$", "", text, flags=re.M | re.S)
    names = []
    for m in re.finditer(macro_re + r"\s*\(\s*(\w+)", text):
        if m.group(1) in ("NAME", "N"):
            continue
        if m.group(1) not in names:
            names.append(m.group(1))
    for n in names:
        add_target(prefix + n, arch, theme, "", arch + "/" + deffile + " (base name; type/predication suffixes generated at runtime)")


def rs6000():
    d = os.path.join(CONFIG, "rs6000")
    stanza = "always"
    for line in open(os.path.join(d, "rs6000-builtins.def"), encoding="utf-8"):
        if line.startswith(";"):
            continue
        s = re.match(r"^\[(\S+)\]", line)
        if s:
            stanza = s.group(1)
            continue
        m = re.match(r"^\s+[^;\[]*?\b(__builtin_\w+)\s*\(", line)
        if m:
            add_target(m.group(1), "rs6000", stanza, stanza, "rs6000/rs6000-builtins.def")
    stanza = "overload"
    for line in open(os.path.join(d, "rs6000-overload.def"), encoding="utf-8"):
        if line.startswith(";"):
            continue
        m = re.match(r"^\[(\w+),\s*(\w+),\s*(\w+)(?:,\s*([^\]]+))?\]", line)
        if m:
            feat = (m.group(4) or "").strip()
            for n in (m.group(2), m.group(3)):
                if n != "SKIP":
                    add_target(n, "rs6000", "overload" + ("/" + feat.lower() if feat else ""), feat, "rs6000/rs6000-overload.def")


def gcn():
    text = preprocessed("gcn", "gcn.cc")
    for e in table_entries(text, "gcn_builtins"):
        lit = LIT.search(e)
        if lit:
            add_target("__builtin_gcn_" + lit.group(1), "gcn", "base", "", "gcn/gcn.cc:gcn_builtins")


def s390_themes():
    themes = {}
    text = open(os.path.join(CONFIG, "s390", "s390-builtins.def"), encoding="utf-8").read()
    for kind, name, rest in re.findall(r"^(B_DEF|OB_DEF|OB_DEF_VAR)\s*\(\s*(\w+)\s*,([^\n]*)", text, re.M):
        flags = re.findall(r"\bB_([A-Z0-9_]+)\b", rest)
        isa = [f.lower() for f in flags if f not in ("DEP", "INT")]
        theme = isa[0] if isa else ("overload-variant" if kind == "OB_DEF_VAR" else "base")
        themes["__builtin_" + name] = (theme, ",".join(f.lower() for f in flags))
    for i, r in enumerate(rows):
        if r[1] == "systemz" and r[0] in themes:
            rows[i] = (r[0], r[1], themes[r[0]][0], themes[r[0]][1]) + r[4:]


def targets(generic_names):
    for arch in sorted(os.listdir(CONFIG)):
        if os.path.isdir(os.path.join(CONFIG, arch)) and arch not in ("rs6000",):
            harvest_target_rows(arch, generic_names)
    simd_tables("aarch64", "aarch64-builtins.cc", [
        ("aarch64_simd_builtin_data", "__builtin_aarch64_", "advsimd", True)])
    simd_tables("arm", "arm-builtins.cc", [
        ("neon_builtin_data", "__builtin_neon_", "neon", True),
        ("vfp_builtin_data", "__builtin_neon_", "vfp", True),
        ("mve_builtin_data", "__builtin_mve_", "mve", False),
        ("acle_builtin_data", "__builtin_arm_", "acle", False),
        ("cde_builtin_data", "__builtin_arm_", "cde", False)])
    gcn()
    rs6000()
    s390_themes()
    for f, theme in (("aarch64-sve-builtins-base.def", "sve/intrinsics"),
                     ("aarch64-sve-builtins-sve2.def", "sve2/intrinsics"),
                     ("aarch64-sve-builtins-sme.def", "sme/intrinsics")):
        runtime_base_names("aarch64", f, r"\bDEF_S[VM]E_FUNCTION\w*", "", theme)
    runtime_base_names("aarch64", "aarch64-neon-sve-bridge-builtins.def", r"\bDEF_NEON_SVE_FUNCTION\w*", "", "sve-neon-bridge/intrinsics")
    runtime_base_names("aarch64", "aarch64-neon-builtins-base.def", r"\bDEF_NEON_FUNCTION\w*", "", "advsimd/intrinsics")
    runtime_base_names("aarch64", "aarch64-simd-pragma-builtins.def", r"\bENTRY\w*", "", "advsimd/pragma-intrinsics")
    runtime_base_names("arm", "arm-mve-builtins-base.def", r"\bDEF_MVE_FUNCTION\w*", "__arm_", "mve/intrinsics")
    for f, pre, theme in (("riscv-vector-builtins-functions.def", "__riscv_", "rvv/intrinsics"),
                          ("thead-vector-builtins-functions.def", "__riscv_th_", "rvv-thead/intrinsics"),
                          ("xuantie-vector-builtins-functions.def", "__riscv_th_", "rvv-xuantie/intrinsics"),
                          ("sifive-vector-builtins-functions.def", "__riscv_", "rvv-sifive/intrinsics"),
                          ("andes-vector-builtins-functions.def", "__riscv_", "rvv-andes/intrinsics")):
        runtime_base_names("riscv", f, r"\bDEF_RVV_FUNCTION", pre, theme)


if __name__ == "__main__" and not os.environ.get("GCC_GENERIC_ONLY"):
    targets({r[0] for r in rows})
    seen = set()
    with open(OUT, "w") as f:
        f.write("name\ttarget\ttheme\tfeature\theader\tlangs\tprototype\tsource\n")
        for r in sorted(rows, key=lambda r: (r[1], r[2], r[0])):
            key = (r[0], r[1])
            if key in seen:
                continue
            seen.add(key)
            f.write("\t".join(x.replace("\t", " ") for x in r) + "\n")
    print(len(seen), "unique (name, target) rows")
