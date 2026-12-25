"""Write flat lists and a <compiler>/<target>/<theme>.txt tree from the TSVs.

usage: make_tree.py <out-dir>   (reads <out-dir>/gcc_builtins.tsv and clang_builtins.tsv)
"""
import csv, os, re, sys
from collections import defaultdict

out = sys.argv[1]
for compiler in ("gcc", "clang"):
    path = os.path.join(out, compiler + "_builtins.tsv")
    rows = list(csv.DictReader(open(path, encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE))
    names = sorted({r["name"] for r in rows})
    with open(os.path.join(out, compiler + "_builtins_flat.txt"), "w") as f:
        f.write("\n".join(names) + "\n")
    groups = defaultdict(set)
    for r in rows:
        theme = re.sub(r"[^\w./+-]", "_", r["theme"]).strip("/") or "base"
        groups[(r["target"], theme)].add(r["name"])
    root = os.path.join(out, "tree", compiler)
    for (target, theme), ns in groups.items():
        p = os.path.join(root, target, theme + ".txt")
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w") as f:
            f.write("\n".join(sorted(ns)) + "\n")
    with open(os.path.join(root, "INDEX.tsv"), "w") as f:
        f.write("target\ttheme\tcount\n")
        for (target, theme), ns in sorted(groups.items()):
            f.write(f"{target}\t{theme}\t{len(ns)}\n")
    print(compiler, len(rows), "rows,", len(names), "unique names,", len(groups), "theme files")
