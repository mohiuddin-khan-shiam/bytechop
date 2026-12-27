# Changelog

All notable changes to `bytechop` are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-12-27

### Added
- Streaming FNV-1a 64-bit hash computation and `--verify` integrity check (`--mode hash`).
- Streaming byte-frequency histogram and Shannon-entropy analyzer (`--mode stats`).
- Streaming duplicate-line deduplicator with dynamic open-addressing hash table, exact byte comparison, `--ignore-case`, `--normalize-crlf`, and `--skip-empty` (`--mode dedup`).
- Streaming file chunker by `--lines` or `--bytes` (with `B`/`K`/`M`/`G` suffix parsing) and per-chunk FNV-1a manifest (`--mode chunk`).
- JSON output (`--json`) for `stats`, `hash`, and `chunk`.
- Deterministic exit codes (`0`–`5`), CMake + CTest suite, convenience `Makefile`, and sample log fixture.
