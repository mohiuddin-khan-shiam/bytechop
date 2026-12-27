# Security Policy

## Supported Versions

| Version | Supported |
| ------- | --------- |
| `1.0.x` | Yes       |

## Reporting a Vulnerability

If you discover a memory-safety issue, integer overflow, path traversal bug, or denial-of-service defect in `bytechop`:

1. **Do not** open a public issue with exploit details.
2. Report privately to the maintainer via GitHub Private Vulnerability Reporting (when hosted on GitHub).
3. Include a minimal reproduction input, compiler version, flags, and sanitizer output (ASan/UBSan) if available.

We aim to acknowledge reports within 72 hours and publish fixes with regression tests promptly.

## Hardening Practices

- Strict C11 compilation with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`
- Zero banned functions (`gets`, `strcpy`, `strcat`, `sprintf`)
- Checked arithmetic for size parsing and dynamic buffer/table allocation
- CI verification with AddressSanitizer and UndefinedBehaviorSanitizer on Linux
