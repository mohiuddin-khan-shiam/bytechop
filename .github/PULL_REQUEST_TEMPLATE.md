## Summary

Describe the change and why it is needed.

## Verification Checklist

- [ ] Compiles cleanly with C11 and `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`
- [ ] Zero unsafe C functions introduced (`gets`, `strcpy`, `strcat`, `sprintf`)
- [ ] Unit tests added/updated in `tests/test_bytechop.c`
- [ ] `ctest --output-on-failure` passes locally
- [ ] Documentation (`README.md`, `CHANGELOG.md`) updated if user-facing behavior changed
