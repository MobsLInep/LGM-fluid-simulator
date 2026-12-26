#!/usr/bin/env python3
"""Break copies of the 2D and 3D solvers in ten ways and check that the tests notice.

The working tree is never modified. The unbroken copy is built and tested
first: if that fails, a failing test would prove nothing. A break that no
longer applies to the source, or does not compile, is an error, not a catch.

Usage: python3 scripts/break_solver.py [--jobs N]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parent.parent
SOLVER = "src/simulation/lbm_simulator.cpp"
SOLVER_3D = "src/simulation/lbm_simulator_3d.cpp"
CONSTANTS = "src/math/constants.h"

# name, file, exact text (must occur once), replacement
BREAKS = [
    ("zero the collision output", SOLVER,
     "return f - omega * (f - feq) + push;",
     "return 0.0 * (f - omega * (f - feq) + push);"),
    ("relaxation rate x 1.1", SOLVER,
     "const double omega = 1.0 / config.tau;",
     "const double omega = 1.1 / config.tau;"),
    ("drop the force", SOLVER,
     "F[k] = w[k] / cs2 * c[k].dot(force);",
     "F[k] = 0.0 * w[k] / cs2 * c[k].dot(force);"),
    ("swap two entries in opposite", CONSTANTS,
     "opposite = {0, 3, 4, 1, 2, 7, 8, 5, 6};",
     "opposite = {0, 4, 3, 1, 2, 7, 8, 5, 6};"),
    ("skip the bounce-back", SOLVER,
     "f[links[i].to] = f[links[i].from] + links[i].push;",
     "f[links[i].to] += 0.0 * (f[links[i].from] + links[i].push);"),
    ("3D: relaxation rate x 1.1", SOLVER_3D,
     "const Real omega = static_cast<Real>(1.0 / config.tau),",
     "const Real omega = static_cast<Real>(1.1 / config.tau),"),
    ("3D: drop the force", SOLVER_3D,
     "F[k] = static_cast<Real>(d3q19::w[k] / cs2",
     "F[k] = static_cast<Real>(0.0 * d3q19::w[k] / cs2"),
    ("3D: swap two entries in opposite", CONSTANTS,
     "opposite = {0, 2, 1, 4, 3, 6, 5, 8, 7,",
     "opposite = {0, 2, 1, 4, 3, 6, 5, 7, 8,"),
    ("3D: bounce back on every second step", SOLVER_3D,
     "else f[link.inside] = f[link.outside] + link.push;",
     "else f[link.inside] += Real{0} * (f[link.outside] + link.push);"),
    ("3D: forget a periodic edge", SOLVER_3D,
     "if (odd && config.periodicZ) wrapZ();",
     "if (odd && config.periodicZ && false) wrapZ();"),
]


def run(cmd, env=None):
    p = subprocess.run([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True, encoding="utf-8", errors="replace", env=env)
    return p.returncode, p.stdout


def copy_tree(dst):
    dst.mkdir()
    shutil.copy(ROOT / "CMakeLists.txt", dst)
    for d in ("src", "tests", "bench"):
        shutil.copytree(ROOT / d, dst / d)


def build(src, doctest=None):
    configure = ["cmake", "-S", src, "-B", src / "build", "-DCMAKE_BUILD_TYPE=Release", "-DLBM_BUILD_APP=OFF"]
    if doctest:
        configure.append(f"-DFETCHCONTENT_SOURCE_DIR_DOCTEST={doctest}")
    for cmd in (configure, ["cmake", "--build", src / "build", "--config", "Release", "--target", "lbm_tests"]):
        code, out = run(cmd)
        if code:
            raise RuntimeError(f"build failed:\n{out[-3000:]}")


def failed_tests(src, jobs):
    """Names of the failing tests. Raises unless every test ran."""
    env = dict(os.environ, OMP_NUM_THREADS="1")
    report = src / "result.xml"
    code, out = run(["ctest", "--test-dir", src / "build", "-C", "Release", "-j", jobs, "--timeout", "900",
                     "--output-junit", report], env)
    # The report's format is fixed; the text ctest prints changes between versions.
    results = {t.get("name"): t.get("status") for t in ElementTree.parse(report).iter("testcase")} if report.exists() else {}
    names = [name for name, status in results.items() if status == "fail"]
    if not results or set(results.values()) - {"run", "fail"} or bool(code) != bool(names):
        raise RuntimeError(f"ctest did not run every test:\n{out[-3000:]}")
    return names


def try_break(work, index, doctest):
    name, file, old, new = BREAKS[index]
    src = work / f"break{index + 1}"
    copy_tree(src)
    path = src / file
    text = path.read_text(encoding="utf-8")
    if text.count(old) != 1:
        raise RuntimeError(f"'{name}' no longer applies: expected its text once in {file}, found {text.count(old)}")
    path.write_text(text.replace(old, new), encoding="utf-8")
    build(src, doctest)
    return failed_tests(src, 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2),
                        help="how many broken copies to test at once")
    args = parser.parse_args()

    ok = True
    with tempfile.TemporaryDirectory(prefix="break_solver_") as tmp:
        work = Path(tmp)
        copy_tree(work / "unbroken")
        build(work / "unbroken")
        doctest = work / "unbroken" / "build" / "_deps" / "doctest-src"
        with ThreadPoolExecutor(args.jobs) as pool:
            control = pool.submit(failed_tests, work / "unbroken", 2)
            broken = [pool.submit(try_break, work, i, doctest) for i in range(len(BREAKS))]
            names = control.result()
            print(f"{'unbroken solver':32} {'all tests pass' if not names else 'FAILS: ' + ', '.join(names)}")
            ok = not names
            for (name, *_), future in zip(BREAKS, broken):
                try:
                    caught = future.result()
                except RuntimeError as e:
                    print(f"{name:32} ERROR: {e}")
                    ok = False
                    continue
                print(f"{name:32} " + (f"caught by {len(caught)}: " + "; ".join(caught) if caught else "NOT CAUGHT"))
                ok = ok and bool(caught)
    print("every break was caught" if ok else "the tests are NOT good enough")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
