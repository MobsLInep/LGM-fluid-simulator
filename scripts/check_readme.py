#!/usr/bin/env python3
"""Check that the README names only files that exist and commands that CI runs."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
readme = (ROOT / "README.md").read_text(encoding="utf-8")
workflow = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
problems = []

# Linked files, and paths written as `like/this`.
names = re.findall(r"\]\(([^)#]+)\)", readme) + re.findall(r"`([\w./-]+/[\w./-]*)`", readme)
for name in names:
    if name.startswith("http"):
        continue
    if name.startswith("build/bin/"):
        target = Path(name).name.removesuffix(".exe")
        if not re.search(rf"add_executable\({re.escape(target)}\s", cmake):
            problems.append(f"no program called {target} is built")
    elif not (ROOT / name).exists():
        problems.append(f"{name} does not exist")

commands = re.findall(r"^(?:cmake|ctest) .+$", readme, re.M)
if len(commands) < 3:
    problems.append("the build commands are missing")
problems += [f"CI does not run: {c}" for c in commands if not re.search(rf"{re.escape(c)}$", workflow, re.M)]

print("\n".join(problems) or f"README ok: {len(names)} names and {len(commands)} commands checked")
sys.exit(bool(problems))
