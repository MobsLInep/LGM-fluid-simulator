# Incidents

An audit on 23 December 2026 found seven problems. Each one was reproduced before it was fixed.

## 1. The window stayed black

**Wrong:** The flow started with a push of 0.000001, but the renderer needed a speed near 0.001 to light a pixel. After 200 frames the program quit.

**Found:** By printing the fastest speed in the grid: 0.00000033, about 3,000 times too slow to see.

**Fix:** The default scene starts with fluid already moving. Colours scale to the current range. The window runs until it is closed.

**Guard:** One test repeats the original tiny push and requires bright pixels. Another reads a saved PNG and requires 10% of it to be lit. `--check-window` checks a real window after one second.

## 2. The tests couldn't fail

**Wrong:** The tests used `assert`. The build forced Release mode, which defines `NDEBUG`, and that deletes every `assert`. The tests ran and checked nothing.

**Found:** By replacing the collision result with 0.0. All three tests still passed.

**Fix:** The tests use doctest, whose checks stay on in every build. Release is now only the default.

**Guard:** `scripts/break_solver.py` breaks a copy of the solver in five ways, and fails if the tests miss one. CI runs it.

## 3. The channel test was too weak

**Wrong:** It checked the flow after 3,000 steps, at 46% of its final speed. It then divided by its own maximum, which hid the missing half, and allowed 20% error.

**Found:** By comparing the peak speed with the exact formula, F·H²/(8ν), instead of with itself.

**Fix:** The test runs until the flow stops changing, and compares real speeds with the exact parabola. The error is 0.14%.

**Guard:** The channel test allows 1%. A second test requires the error to fall at least 3.5 times when the resolution doubles.

## 4. It only built on Windows

**Wrong:** Two files included `windows.h`, and CMake linked the Windows library `gdi32` on every system.

**Found:** By building on Linux, which stopped at `windows.h: No such file or directory`.

**Fix:** raylib replaced the Windows code. It opens a window the same way on all three systems, and CMake downloads it. The solver became a separate library with no window code.

**Guard:** GitHub Actions builds and tests every push on Linux, Windows and macOS.

## 5. There was no GPU code

**Wrong:** The project advertised a WebGPU path. Nothing loaded the shaders, `dispatch` only checked that its arguments were positive, and `ENABLE_WEBGPU` only printed a message.

**Found:** By searching for whatever loaded the shader files. Nothing did.

**Fix:** Deleted. Code that pretends to work is worse than none. The speed came from the CPU solver instead (incident 7).

**Guard:** No test can prove that a feature is absent. The README now says the program is CPU only, and the benchmark shows what that achieves.

## 6. The README described another program

**Wrong:** It promised OpenGL and GLSL, listed files that didn't exist, and gave a run command for a program that wasn't built.

**Found:** By checking each file and command it named against the repository.

**Fix:** Rewritten from the code. Each number comes from a test, the benchmark or a command that prints it.

**Guard:** `scripts/check_readme.py` fails if the README names a missing file, or if its build commands differ from the ones CI runs. The accuracy limits are enforced by the tests.

## 7. It was slow

**Wrong:** Every step allocated a new array. The nine values of a cell sat side by side, so the processor couldn't handle several cells at once.

**Found:** By benchmarking. The original managed 8.1 million cell updates per second at 512×512 on my laptop.

**Fix:** One array per direction, one combined loop, and two buffers that swap. Memory then became the limit, so strips of rows advance 16 steps while in cache. Now 196.

**Guard:** `lbm_bench` measures speed. A test requires the strips to give exactly the same result as single steps.
