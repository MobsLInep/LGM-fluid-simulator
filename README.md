# LBM fluid simulator

[![CI](https://github.com/MobsLInep/LGM-fluid-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/MobsLInep/LGM-fluid-simulator/actions/workflows/ci.yml)

A fluid simulator in C++20, in 2D and 3D, that you can push around with the mouse. It uses the lattice Boltzmann method (D2Q9 and D3Q19 lattices) and runs on the CPU.

![Flow past a cylinder: speed above, vorticity below](docs/cylinder.gif)

*Flow past a cylinder at Re = 100. Speed above, vorticity below. Made by `scripts/make_gif.sh`.*

![Flow past a sphere: speed on a cut above, vortices below](docs/sphere.gif)

*The same in 3D: flow past a sphere at Re = 300. Speed on a cut through the middle above, vortices below. The loops that leave the sphere are called hairpin vortices.*

## Build and run

You need CMake 3.25 or newer and a C++20 compiler. CMake downloads [raylib](https://www.raylib.com) and [doctest](https://github.com/doctest/doctest). On Linux, install the X11 headers first:

```sh
sudo apt-get install -y libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

These are the commands CI runs on Linux, Windows and macOS:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure --parallel 2
```

The program is `build/bin/lbm-fluid-simulator`, or `build/bin/Release/lbm-fluid-simulator.exe` with Visual Studio.

| Input | Action |
|---|---|
| Drag | push the fluid |
| Right-drag | draw a wall; hold Shift to erase |
| Space, R | pause, reset |
| V | switch between speed and vorticity |
| 1, 2, 3 | cylinder, lid-driven cavity, channel |

To run without a window and save PNG frames and CSV data:

```sh
build/bin/lbm-fluid-simulator --headless --preset cavity --steps 20000 --every 1000 --out out
```

`--help` lists every option.

### In 3D

```sh
build/bin/lbm-fluid-simulator --3d
```

The box is cut by a plane, which shows the speed. The mouse works on that plane, and moves the fluid along it.

| Input | Action |
|---|---|
| Drag on the cut | push the fluid |
| Right-drag on the cut | draw a wall; hold Shift to erase |
| Drag beside the cut, or arrow keys | turn the box |
| Mouse wheel | zoom |
| [ and ] | move the cut |
| C | cut across another axis |
| V | switch between speed and vortices |
| Space, R | pause, reset |
| 1, 2, 3 | sphere, lid-driven cube, square duct |

A push in the duct with vortices switched on makes a vortex ring.

`--headless` works in 3D too. It saves the last state as `field.vtk`, which [ParaView](https://www.paraview.org) opens.

Vorticity alone would mostly show the shear along the walls. So the 3D view shows only the part that belongs to swirling motion, 2√Q from the Q criterion of Hunt et al. (1988).

## Accuracy

Each row is a test that fails if the result leaves its limit. `build/bin/lbm_tests` prints the measured values.

| Test | Measured | Limit |
|---|---|---|
| Channel flow, 30 cells across, against the exact parabola | 0.14% error (L2) | 1% |
| Drop in that error when the resolution doubles (15, 30, 60 cells) | 4.0 times | at least 3.5 times |
| Viscosity from a decaying Taylor–Green vortex, 64×64 | 0.07% error | 1% |
| Change in total mass over the same run | 6 × 10⁻¹⁴ | 10⁻¹² |
| Lid-driven cavity, 129×129, Re = 100, against Ghia et al. (1982) | within 0.005 of the lid speed | 0.02 |

And in 3D:

| Test | Measured | Limit |
|---|---|---|
| A scene that is the same at every depth, against the 2D solver | 0.0014% of the inflow speed | 0.01% |
| Square duct, 20×20 cells across, against the exact series | 0.42% error (L2) | 1% |
| Drop in that error when the resolution doubles (10, 20, 40 cells) | 4.0 times | at least 3.5 times |
| Viscosity from a decaying Arnold–Beltrami–Childress flow, 48×48×48 | 0.07% error | 1% |
| Change in total mass over the same run | 1.3 × 10⁻⁹ | 10⁻⁶ |
| Drag on a cubic array of balls, against Sangani and Acrivos (1982) | 2.2% to 2.9% too high | 5% |

The first row is a strong check, because the 3D lattice seen along one axis is exactly the 2D lattice. Another test compares the solver, which updates its array in place, with a simple textbook version.

`scripts/break_solver.py` checks the tests themselves. It breaks copies of the two solvers in ten ways, five each, and the tests catch all ten.

### Vortex shedding

About 0.165 is the expected Strouhal number for a cylinder at Re = 100 without side walls. `build/bin/lbm-fluid-simulator --strouhal` measures it at three wall distances:

| Distance between the walls | Strouhal number |
|---|---|
| 7.6 diameters (the preset) | 0.183 |
| 15.2 diameters | 0.173 |
| 30.4 diameters | 0.170 |

The preset's walls raise it by 7% over the widest channel, because the fluid has to speed up to squeeze past the cylinder. The widest channel is still 3% above 0.165. I haven't separated how much of that is the remaining walls and how much is the coarse cylinder, which is 24 cells across.

For a sphere at Re = 300, Johnson and Patel (1999) found 0.136 without side walls. `--3d --strouhal` gives:

| Distance between the walls | Strouhal number |
|---|---|
| 3.9 diameters (the preset) | 0.138 |
| 5.9 diameters | 0.133 |
| 7.9 diameters | 0.132 |

That the preset comes closest is partly luck. Its walls raise the number, and the sphere, only 12 cells across, seems to lower it.

## Speed

Million cell updates per second (MLUPS), in double precision. Median of seven runs of `build/bin/lbm_bench` on a laptop with an Intel i5-12450H and GCC 13.3. Repeat runs at 512×512 ranged from 174 to 196:

| Grid | Before the rewrite | Now, 1 thread | Now, 4 threads |
|---|---|---|---|
| 256×256 | 11.9 | 147 | 476 |
| 512×512 | 12.6 | 121 | 196 |
| 1024×1024 | 9.9 | 117 | 110 |

"Before" is commit `757f5d1`. Three changes account for the gain: one array per direction, so the compiler can vectorise the loop; collision and streaming combined in a single pass; and advancing a strip of rows up to 16 steps while it is in cache. A test checks that working in strips gives exactly the same numbers as single steps.

The 3D solver, in single precision, on a different machine: a shared cloud server with a 2.3 GHz Intel Xeon. Other users of the server made the speed vary, so these are ranges over several runs:

| Grid | 1 thread | 2 threads |
|---|---|---|
| 64×64×64 | 120 to 125 | 150 to 235 |
| 96×96×96 | 80 to 110 | 160 to 245 |
| 128×128×128 | 75 to 100 | 120 to 145 |

Memory traffic limits 3D even more than 2D. So the 3D solver keeps one array instead of two and updates it in place (the "AA pattern"), in single precision. That takes 76 bytes per cell instead of 304.

## Known limits

- CPU only.
- Speeds must stay well below the lattice sound speed of 0.58. Pushes are capped at 0.2. If a run still becomes unstable, the window resets it.
- Curved walls are built from whole cells, so their edges are stepped. The 3D view smooths the shading, but not the flow.
- The 3D presets are small, up to 128×49×49 cells, so that they run live. The 3D solver doesn't use the strips described above.
- The 3D window draws fewer pixels when the computer can't keep up.
- Large grids gain nothing from threads on the laptop above: at 1024×1024, four are no faster than one. `OMP_NUM_THREADS` changes the number of threads.
- Calling `step(1)` in a loop is much slower than one `step(n)`, because it can't reuse the cache: 39 against 196 at 512×512.
- Apple's compiler comes without OpenMP, so a default macOS build uses one thread.

## Where things are

- `src/simulation/` – the 2D and 3D solvers, built as the library `lbm_core`
- `src/core/` – presets, drawing, windows and headless mode; files for 3D end in `_3d`
- `tests/`, `bench/`, `scripts/` – tests, benchmark, and the scripts named above
- `docs/incidents.md` – what was wrong with this project and how it was fixed

Licensed under the [MIT License](LICENSE).
