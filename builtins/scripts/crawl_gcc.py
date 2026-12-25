import sys, os, re, urllib.request

base = "https://gcc.gnu.org/onlinedocs/gcc/"
out = sys.argv[1]
root = "Built-in-Functions.html"
seen, queue, keep, ups = set(), [root], [], {}


def fetch(p):
    path = os.path.join(out, p)
    if os.path.exists(path):
        return open(path, encoding="utf-8", errors="replace").read()
    with urllib.request.urlopen(base + p) as r:
        d = r.read().decode("utf-8", "replace")
    open(path, "w").write(d)
    return d


def in_section(p):
    hops = 0
    while p and p != root and hops < 20:
        p = ups.get(p)
        hops += 1
    return p == root


while queue:
    p = queue.pop(0)
    if p in seen:
        continue
    seen.add(p)
    d = fetch(p)
    m = re.search(r'<link href="([^"#]+)" rel="up"', d)
    ups[p] = m.group(1) if m else None
    if p != root and not in_section(p):
        continue
    keep.append(p)
    for l in re.findall(r'href="([A-Za-z0-9_\-]+\.html)', d):
        if l not in seen:
            queue.append(l)

open(os.path.join(out, "PAGES"), "w").write("\n".join(keep) + "\n")
print(len(keep), "pages in section;", len(seen), "fetched")
