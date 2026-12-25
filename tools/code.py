#!/usr/bin/env python3
"""Prints parts of source files, so that nobody has to read a whole one. Needs universal-ctags.

  tools/code.py outline FILE...     every class, enum and function, with its line numbers
  tools/code.py show NAME [PATH]    the source of one function or type: Handle, App::Handle, Sequencer
"""
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIMIT = 200  # longer definitions are not printed whole


def tags(paths):
    ctags = shutil.which("ctags") or str(pathlib.Path.home() / ".local/bin/ctags")
    if not pathlib.Path(ctags).exists():
        sys.exit("universal-ctags is missing: sudo apt-get install universal-ctags")
    out = subprocess.run(
        [ctags, "-R", "--sort=no", "--languages=C++,Python", "--kinds-C++=cfgsu", "--kinds-Python=cfm",
         "--exclude=FontData.cpp", "--_xformat=%N\t%K\t%F\t%n\t%{end}\t%{scope}", "-x", *paths],
        capture_output=True, text=True, check=True, cwd=ROOT).stdout
    for line in out.splitlines():
        name, kind, path, start, end, scope = (line.split("\t") + [""])[:6]
        scope = scope.split(":", 1)[-1] if scope.split(":", 1)[0] in ("class", "struct") else scope
        if name.startswith("__anon"):
            continue
        yield name, kind, path, int(start), int(end) if end.isdigit() else int(start), scope.replace("monad::", "")


def full_name(name, scope):
    scope = "::".join(p for p in scope.split("::") if p not in ("monad", "") and not p.startswith("__anon"))
    return f"{scope}::{name}" if scope else name


def outline(files):
    last = None
    for name, kind, path, start, end, scope in tags(files):
        if path != last:
            print(f"== {path}")
            last = path
        print(f"{start:5}-{end:<5} {full_name(name, scope)}{'' if kind == 'function' else f'  ({kind})'}")


def show(wanted, paths):
    found = [t for t in tags(paths) if wanted in (t[0], full_name(t[0], t[5]))
             or full_name(t[0], t[5]).endswith("::" + wanted)]
    if not found:
        sys.exit(f"no definition of {wanted}. Try: rg -n '\\b{wanted}\\b' {' '.join(paths)}")
    if len(found) > 3:
        for name, kind, path, start, end, scope in found:
            print(f"{path}:{start}-{end} {full_name(name, scope)} ({kind})")
        print("Give a longer name or a path.")
        return
    for name, kind, path, start, end, scope in found:
        lines = (ROOT / path).read_text(encoding="utf-8").splitlines()[start - 1:end]
        print(f"== {path}:{start}-{end} {full_name(name, scope)}")
        if len(lines) <= LIMIT:
            print("\n".join(f"{start + i}\t{line}" for i, line in enumerate(lines)))
        else:
            print(f"{len(lines)} lines. Its cases and sections; read the range you need:")
            for i, line in enumerate(lines):
                if line.strip().startswith(("case ", "// ")):
                    print(f"{start + i}\t{line.rstrip()[:100]}")


if __name__ == "__main__":
    args = sys.argv[1:]
    if len(args) >= 2 and args[0] == "outline":
        outline(args[1:])
    elif len(args) >= 2 and args[0] == "show":
        show(args[1], args[2:] or ["src", "tests", "tools", "boardtest"])
    else:
        sys.exit(__doc__)
