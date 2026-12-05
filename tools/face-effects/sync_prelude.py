"""Copy prelude.glsl into every face effect that carries it, between its marker lines.

The face effects (effects/face_*/main.frag written by Dafin) share one prelude: the face frame,
warps and noise. GLSL has no #include in Dafin's pipeline, so each shader carries a copy. Edit
prelude.glsl, then run this to update them all:

    python3 -I tools/face-effects/sync_prelude.py [effects folder]
"""
import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
START = "// ---- face prelude:"
END = "// ---- end face prelude ----"


def main(root):
    prelude = open(os.path.join(HERE, "prelude.glsl"), encoding="utf-8").read()
    block = prelude[:prelude.index(END) + len(END)]
    changed = 0
    for path in sorted(glob.glob(os.path.join(root, "*", "*.frag"))):
        text = open(path, encoding="utf-8").read()
        if START not in text:
            continue
        end = text.index(END) + len(END)
        updated = block + text[end:]
        if updated != text:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(updated)
            changed += 1
            print("updated", os.path.relpath(path, root))
    print(f"{changed} shader(s) changed")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "effects"))
