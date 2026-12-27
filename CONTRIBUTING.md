# Contributing to `bytechop`

Thank you for contributing to `bytechop`!

## Guidelines

1. Keep code strictly portable **ISO C11** with **zero external library dependencies**.
2. Compile cleanly with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` (no new warnings).
3. Avoid banned/unsafe C functions (`gets`, `strcpy`, `strcat`, `sprintf`). Use bounded buffers and checked integer arithmetic.
4. Add focused unit tests in `tests/test_bytechop.c` for every new behavior or bug fix.
5. Verify locally before opening a pull request:
   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```
6. Keep PRs small, focused, and clearly described. Do not commit compiled binaries, chunk outputs, or unrelated formatting changes.
