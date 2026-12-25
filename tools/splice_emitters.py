import re, sys
src_path = "src/mesh_builder.cpp"
src = open(src_path, encoding="utf-8").read()
inc = open("tools/new_emitters.inc", encoding="utf-8").read()
parts = re.split(r"^//@@(\w+)\n", inc, flags=re.M)
funcs = {parts[i]: parts[i + 1].rstrip() + "\n" for i in range(1, len(parts), 2)}
for name, body in funcs.items():
    m = re.search(r"^static void %s\(.*?^}\n" % name, src, flags=re.M | re.S)
    if not m:
        print("MISSING", name); sys.exit(1)
    src = src[:m.start()] + body + src[m.end():]
    print("replaced", name)
open(src_path, "w", encoding="utf-8", newline="\n").write(src)
