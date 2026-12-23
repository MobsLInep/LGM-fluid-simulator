# LBM fluid simulator

[![CI](https://github.com/MobsLInep/LGM-fluid-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/MobsLInep/LGM-fluid-simulator/actions/workflows/ci.yml)

A 2D fluid simulator in C++20 that you can push around with the mouse. It uses the lattice Boltzmann method (D2Q9 lattice, BGK collision) and runs on the CPU.

![Flow past a cylinder: speed above, vorticity below](docs/cylinder.gif)

*Flow past a cylinder at Re = 100. Speed above, vorticity below. Made by `scripts/make_gif.sh`.*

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

## Accuracy

Each row is a test that fails if the result leaves its limit. `build/bin/lbm_tests` prints the measured values.

| Test | Measured | Limit |
|---|---|---|
| Channel flow, 30 cells across, against the exact parabola | 0.14% error (L2) | 1% |
| Drop in that error when the resolution doubles (15, 30, 60 cells) | 4.0 times | at least 3.5 times |
| Viscosity from a decaying Taylor–Green vortex, 64×64 | 0.07% error | 1% |
| Change in total mass over the same run | 6 × 10⁻¹⁴ | 10⁻¹² |
| Lid-driven cavity, 129×129, Re = 100, against Ghia et al. (1982) | within 0.005 of the lid speed | 0.02 |

`scripts/break_solver.py` checks the tests themselves. It breaks a copy of the solver in five ways, and the tests catch all five.

### Vortex shedding

About 0.165 is the expected Strouhal number for a cylinder at Re = 100 without side walls. `build/bin/lbm-fluid-simulator --strouhal` measures it at three wall distances:

| Distance between the walls | Strouhal number |
|---|---|
| 7.6 diameters (the preset) | 0.183 |
| 15.2 diameters | 0.173 |
| 30.4 diameters | 0.170 |

The preset's walls raise it by 7% over the widest channel, because the fluid has to speed up to squeeze past the cylinder. The widest channel is still 3% above 0.165. I haven't separated how much of that is the remaining walls and how much is the coarse cylinder, which is 24 cells across.

## Speed

Million cell updates per second (MLUPS), in double precision. Median of seven runs of `build/bin/lbm_bench` on a laptop with an Intel i5-12450H and GCC 13.3. Repeat runs at 512×512 ranged from 174 to 196:

| Grid | Before the rewrite | Now, 1 thread | Now, 4 threads |
|---|---|---|---|
| 256×256 | 11.9 | 147 | 476 |
| 512×512 | 12.6 | 121 | 196 |
| 1024×1024 | 9.9 | 117 | 110 |

"Before" is commit `757f5d1`. Three changes account for the gain: one array per direction, so the compiler can vectorise the loop; collision and streaming combined in a single pass; and advancing a strip of rows up to 16 steps while it is in cache. A test checks that working in strips gives exactly the same numbers as single steps.

## Known limits

- 2D only, and CPU only.
- Speeds must stay well below the lattice sound speed of 0.58. Pushes are capped at 0.2. If a run still becomes unstable, the window resets it.
- Curved walls are built from whole cells, so their edges are stepped.
- Large grids gain nothing from threads on the laptop above: at 1024×1024, four are no faster than one. `OMP_NUM_THREADS` changes the number of threads.
- Calling `step(1)` in a loop is much slower than one `step(n)`, because it can't reuse the cache: 39 against 196 at 512×512.
- Apple's compiler comes without OpenMP, so a default macOS build uses one thread.

## Where things are

- `src/simulation/` – the solver, built as the library `lbm_core`
- `src/core/` – presets, colours, window and headless mode
- `tests/`, `bench/`, `scripts/` – tests, benchmark, and the scripts named above
- `docs/incidents.md` – what was wrong with this project and how it was fixed

Licensed under the [MIT License](LICENSE).
