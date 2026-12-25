import sys, re, html

src = open(sys.argv[1], encoding="utf-8").read()
codes = re.findall(r'<span class="pre">(.*?)</span>|<code[^>]*>(.*?)</code>|<pre>(.*?)</pre>', src, re.S)
txt = html.unescape(re.sub(r"<[^>]+>", "", "\n".join("".join(c) for c in codes)))
ids = set(re.findall(r"\b(_{1,2}[A-Za-z]\w*)\b", txt))

FUNC = re.compile(
    r"^(__builtin_|__c11_atomic_|__atomic_|__sync_|__opencl_atomic_|__hip_atomic_|__scoped_atomic_"
    r"|__bs[fr][dq]$|__bswap|__lzcnt|__popcnt|__ro[lr][bwdq]$|_addcarry_|_subborrow_|_bit_scan_"
    r"|_cast[fu]\d|_l?rot[lr]$|_rotw[lr]$|_mm_popcnt_|_popcnt\d|__dmb$|__dsb$|__isb$|__dcbf$|__cds?g?1?$|__csg$)"
)
TRAIT = re.compile(
    r"^(__is_|__has_(trivial|nothrow|virtual|unique)_|__reference_|__array_(extent|rank)$"
    r"|__can_pass_in_regs$|__type_pack_element$|__make_integer_seq$|__underlying_type$)"
)

funcs = sorted(i for i in ids if FUNC.search(i) and not i.endswith("_"))
traits = sorted(i for i in ids if TRAIT.search(i) and not i.endswith("_"))
open(sys.argv[2], "w").write("\n".join(funcs) + "\n")
open(sys.argv[3], "w").write("\n".join(traits) + "\n")
print(len(funcs), "functions,", len(traits), "type traits")
