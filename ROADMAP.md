# Roadmap

## Planned Enhancements

- Optional CRC32C and SHA-256 pure-C11 digest algorithms alongside FNV-1a 64-bit.
- Memory-capped streaming dedup mode using partitioned disk spill buckets for multi-gigabyte logs.
- Optional delimiter-aware CSV column profiling in `stats` mode.
- Chunk reassembly / manifest verification mode (`--mode join --verify-manifest`).
- Fuzzing harness (libFuzzer / AFL++) targeting CLI option parsing, dedup, and chunker boundaries.
