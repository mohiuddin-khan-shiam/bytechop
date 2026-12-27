# Project Identity — `bytechop`

- **Name:** `bytechop`
- **Language:** C (ISO C11, zero external libraries)
- **Category:** Streaming Systems Utility / Log & Binary CLI
- **Author / Maintainer:** S. M. Mohiuddin Khan Shiam
- **License:** MIT (`LICENSE`)
- **Version:** `1.0.0`
- **Build System:** CMake 3.16+ (`CMakeLists.txt`, CTest) & convenience `Makefile`
- **Core Capabilities:**
  - Streaming byte-frequency histogram and Shannon-entropy analysis (`--mode stats`)
  - Streaming duplicate-line deduplication with exact byte-for-byte comparison (`--mode dedup`)
  - Line- and byte-bounded file chunking with per-chunk FNV-1a manifests (`--mode chunk`)
  - FNV-1a 64-bit checksum generation and verification (`--mode hash`)
- **Safety Posture:** Strict bounds checking, overflow-checked integer parsing and allocation math, zero banned functions (`gets`/`strcpy`/`sprintf`), `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`, deterministic exit codes.
