# bytechop

Fast, portable streaming utility written in pure **C11** with **zero external libraries** for analyzing, deduplicating, chunking, and checksumming logs, CSVs, text, and binary files.

## Features

- **`stats`** — Streaming 256-bucket byte-frequency histogram, line count, ASCII/printable/NUL byte counts, min/max/most-common byte, and Shannon entropy (bits/byte).
- **`dedup`** — Streaming duplicate-line deduplicator backed by a dynamically resizing open-addressing hash table (FNV-1a 64-bit + exact byte comparison). Supports `--ignore-case`, `--normalize-crlf`, and `--skip-empty`. Handles arbitrary line lengths and files without trailing newlines.
- **`chunk`** — Split streams into numbered chunk files (`<prefix>_0001.chunk`, ...) by `--lines <N>` or `--bytes <N[B|K|M|G]>`, printing a manifest with per-chunk byte count, line count, and FNV-1a 64-bit hash.
- **`hash`** — Streaming FNV-1a 64-bit digest with optional `--verify <16-hex-chars>` integrity check (returns exit code `3` on mismatch).
- **Machine-readable output** — `--json` supported in `stats`, `hash`, and `chunk` modes.
- **Deterministic exit codes** — `0` ok/match, `1` usage error, `2` I/O error, `3` checksum mismatch, `4` OOM/overflow, `5` invalid numeric/digest format.

## Build & Test

### CMake + CTest (Recommended)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure -C Release
```

With sanitizers on Linux/macOS:

```bash
cmake -S . -B build-san -DBYTECHOP_ENABLE_SANITIZERS=ON -DBYTECHOP_WERROR=ON
cmake --build build-san
ctest --test-dir build-san --output-on-failure
```

### Direct GCC / Make

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2 -Iinclude src/main.c src/bytechop.c -o bytechop -lm
make test
```

## Usage Examples

```bash
# Byte-frequency & Shannon entropy (JSON)
./bytechop --mode stats --json examples/sample.log

# FNV-1a 64-bit hash & verification
./bytechop --mode hash examples/sample.log
./bytechop --mode hash --verify <digest> examples/sample.log

# Deduplicate repeated log lines
./bytechop --mode dedup examples/sample.log

# Split into 4-line chunks
./bytechop --mode chunk --lines 4 --out-dir chunks --prefix sample --json examples/sample.log
```

## Repository Structure

```text
bytechop/
├── include/bytechop.h      # Public C11 library header
├── src/bytechop.c          # Core streaming implementations
├── src/main.c              # CLI parser and formatters
├── tests/test_bytechop.c   # Standalone C unit test suite
├── examples/sample.log     # Sample application log
├── CMakeLists.txt          # Cross-platform CMake + CTest build
└── Makefile                # Convenience Make wrapper
```

## Security & Portability Notes

- Strict ISO C11 (`-std=c11`, `CMAKE_C_EXTENSIONS OFF`).
- Zero calls to `gets`, `strcpy`, `strcat`, or `sprintf`.
- Checked integer arithmetic on size parsing (`B`/`K`/`M`/`G`) and hash-table/buffer growth.
- Binary-safe I/O (`"rb"`/`"wb"` plus `_setmode(..., _O_BINARY)` on Windows stdin/stdout).

## License

MIT License — © 2026 S. M. Mohiuddin Khan Shiam. See [LICENSE](LICENSE).
