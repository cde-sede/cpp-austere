import sys, os, re, html

d = sys.argv[1]
pages = open(os.path.join(d, "PAGES")).read().split()

KEYWORDS = {
    "if", "while", "for", "switch", "return", "sizeof", "typeof", "__typeof__",
    "alignof", "_Alignof", "__alignof__", "asm", "__asm__", "__attribute__",
    "defined", "do", "else", "case", "int", "void", "char", "long", "short",
    "unsigned", "signed", "float", "double", "const", "volatile", "struct",
    "union", "enum", "static", "extern", "inline", "__extension__", "_Bool",
    "bool", "decltype", "__has_builtin", "main",
    "callback", "doit", "foo", "function_that_never_returns", "get_bits",
    "get_tcb_value", "myprintf", "open", "__open_2", "process", "test",
    "worker", "urbits",
}
NOT_FUNCTION = re.compile(r"^(_HTM_|_XABORT_)|_$")
DECL = re.compile(r"(?:^|[\s*;,(])(?:[A-Za-z_][\w]*[\s*]+)+([A-Za-z_]\w*)\s*\(")
PREFIXED = re.compile(r"\b(__builtin_\w+|__sync_\w+|__atomic_\w+|__lsx_\w+|__lasx_\w+|__arm_\w+)\b")


def text(fragment):
    return html.unescape(re.sub(r"<[^>]+>", "", fragment))


def body(src):
    m = re.search(r'<h[1-6] class="(?:sub)*section"', src)
    src = src[m.start():] if m else src
    end = src.find('<div class="nav-panel">', 1)
    return src if end < 0 else src[:end]


names = {}


def add(name, page):
    if name in KEYWORDS or len(name) < 2 or NOT_FUNCTION.search(name):
        return
    names.setdefault(name, set()).add(page)


for p in pages:
    src = body(open(os.path.join(d, p), encoding="utf-8", errors="replace").read())
    for m in re.finditer(r'<strong class="def-name">(.*?)</strong>', src, re.S):
        for ident in re.findall(r"[A-Za-z_]\w*", text(m.group(1))):
            add(ident, p)
    blocks = re.findall(r"<pre[^>]*>(.*?)</pre>", src, re.S)
    blocks += re.findall(r"<dt[^>]*>(.*?)</dt>", src, re.S)
    blocks += re.findall(r"<td[^>]*>\s*<code[^>]*>(.*?)</code>\s*</td>", src, re.S)
    for b in blocks:
        for line in text(b).splitlines():
            line = re.sub(r"//.*|/\*.*?\*/", "", line)
            if "=" in line or "{" in line or "#" in line:
                continue
            for m in DECL.finditer(line):
                add(m.group(1), p)
            first = re.match(r"\s*([A-Za-z_]\w*)\s*\(", line)
            if first and p.startswith(("MSP430", "Directly-mapped", "Raw-read", "Other-Built-in-Functions")):
                add(first.group(1), p)
    for ident in PREFIXED.findall(text(src)):
        add(ident, p)
    if p == "Library-Builtins.html":
        for c in re.findall(r'<code class="code">([A-Za-z_]\w*)</code>', src):
            add(c, p)

out = sys.argv[2]
with open(out, "w") as f:
    for n in sorted(names):
        f.write(n + "\n")
with open(out + ".bypage", "w") as f:
    for n in sorted(names):
        f.write(n + "\t" + ",".join(sorted(names[n])) + "\n")
print(len(names))
