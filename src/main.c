#include "bytechop.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

typedef struct bc_cli_opts {
    bc_mode_t mode;
    const char *input_path;
    const char *output_path;
    const char *out_dir;
    const char *prefix;
    const char *verify_hex;
    uint64_t max_lines;
    uint64_t max_bytes;
    bool json;
    bool ignore_case;
    bool normalize_crlf;
    bool skip_empty;
    bool show_help;
    bool show_version;
} bc_cli_opts_t;

static void print_usage(FILE *fp) {
    fprintf(fp,
            "bytechop %s — streaming log/CSV/text/binary utility (C11, zero deps)\n"
            "\n"
            "Usage:\n"
            "  bytechop --mode <stats|dedup|chunk|hash> [options] [input]\n"
            "\n"
            "Modes:\n"
            "  stats                 Byte-frequency histogram and Shannon entropy\n"
            "  dedup                 Streaming duplicate-line deduplicator\n"
            "  chunk                 Split input stream into numbered chunk files\n"
            "  hash                  Compute/verify FNV-1a 64-bit checksum\n"
            "\n"
            "Common options:\n"
            "  -m, --mode <mode>     Operation mode (stats|dedup|chunk|hash)\n"
            "  -i, --input <path>    Input file path (default: '-' for stdin)\n"
            "  -o, --output <path>   Output file path (dedup/stats/hash; default: stdout)\n"
            "      --json            Emit machine-readable JSON (stats, hash, chunk)\n"
            "  -h, --help            Show this help message and exit\n"
            "  -V, --version         Show version information and exit\n"
            "\n"
            "Hash options:\n"
            "      --verify <hex>    Verify against 16-hex-char FNV-1a 64-bit digest\n"
            "\n"
            "Dedup options:\n"
            "      --ignore-case     ASCII case-insensitive duplicate matching\n"
            "      --normalize-crlf  Treat CRLF and LF line endings as equivalent\n"
            "      --skip-empty      Drop empty lines\n"
            "\n"
            "Chunk options:\n"
            "      --lines <N>       Maximum lines per chunk\n"
            "      --bytes <N[KMG]>  Maximum bytes per chunk (supports B/K/M/G)\n"
            "      --out-dir <dir>   Directory for chunk files\n"
            "      --prefix <name>   Chunk filename prefix (default: 'chunk')\n"
            "\n"
            "Exit codes:\n"
            "  0  ok / hash match\n"
            "  1  invalid usage\n"
            "  2  i/o error\n"
            "  3  hash verification mismatch\n"
            "  4  out of memory / overflow\n"
            "  5  invalid format\n",
            BYTECHOP_VERSION);
}

static bool parse_mode(const char *s, bc_mode_t *out) {
    if (strcmp(s, "stats") == 0) {
        *out = BC_MODE_STATS;
        return true;
    }
    if (strcmp(s, "dedup") == 0) {
        *out = BC_MODE_DEDUP;
        return true;
    }
    if (strcmp(s, "chunk") == 0) {
        *out = BC_MODE_CHUNK;
        return true;
    }
    if (strcmp(s, "hash") == 0) {
        *out = BC_MODE_HASH;
        return true;
    }
    return false;
}

static void print_json_escaped(FILE *out, const char *s) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        unsigned char c = *p;
        switch (c) {
            case '"':
                fputs("\\\"", out);
                break;
            case '\\':
                fputs("\\\\", out);
                break;
            case '\b':
                fputs("\\b", out);
                break;
            case '\f':
                fputs("\\f", out);
                break;
            case '\n':
                fputs("\\n", out);
                break;
            case '\r':
                fputs("\\r", out);
                break;
            case '\t':
                fputs("\\t", out);
                break;
            default:
                if (c < 0x20u) {
                    fprintf(out, "\\u%04x", (unsigned int)c);
                } else {
                    fputc((int)c, out);
                }
                break;
        }
    }
    fputc('"', out);
}

static bc_exit_code_t parse_args(int argc, char **argv, bc_cli_opts_t *opts) {
    memset(opts, 0, sizeof(*opts));
    opts->input_path = "-";
    opts->prefix = "chunk";

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            opts->show_help = true;
            return BC_OK;
        }
        if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
            opts->show_version = true;
            return BC_OK;
        }
        if (strcmp(arg, "-m") == 0 || strcmp(arg, "--mode") == 0) {
            if (i + 1 >= argc || !parse_mode(argv[++i], &opts->mode)) {
                fprintf(stderr, "error: invalid or missing --mode value\n");
                return BC_ERR_USAGE;
            }
            continue;
        }
        if (strcmp(arg, "-i") == 0 || strcmp(arg, "--input") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for %s\n", arg);
                return BC_ERR_USAGE;
            }
            opts->input_path = argv[++i];
            continue;
        }
        if (strcmp(arg, "-o") == 0 || strcmp(arg, "--output") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for %s\n", arg);
                return BC_ERR_USAGE;
            }
            opts->output_path = argv[++i];
            continue;
        }
        if (strcmp(arg, "--out-dir") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for --out-dir\n");
                return BC_ERR_USAGE;
            }
            opts->out_dir = argv[++i];
            continue;
        }
        if (strcmp(arg, "--prefix") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for --prefix\n");
                return BC_ERR_USAGE;
            }
            opts->prefix = argv[++i];
            continue;
        }
        if (strcmp(arg, "--verify") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for --verify\n");
                return BC_ERR_USAGE;
            }
            opts->verify_hex = argv[++i];
            continue;
        }
        if (strcmp(arg, "--lines") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for --lines\n");
                return BC_ERR_USAGE;
            }
            if (!bc_parse_u64(argv[++i], &opts->max_lines) || opts->max_lines == 0u) {
                fprintf(stderr, "error: invalid --lines value (must be >= 1)\n");
                return BC_ERR_FORMAT;
            }
            continue;
        }
        if (strcmp(arg, "--bytes") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: missing value for --bytes\n");
                return BC_ERR_USAGE;
            }
            if (!bc_parse_size(argv[++i], &opts->max_bytes) || opts->max_bytes == 0u) {
                fprintf(stderr, "error: invalid --bytes value (must be >= 1)\n");
                return BC_ERR_FORMAT;
            }
            continue;
        }
        if (strcmp(arg, "--json") == 0) {
            opts->json = true;
            continue;
        }
        if (strcmp(arg, "--ignore-case") == 0) {
            opts->ignore_case = true;
            continue;
        }
        if (strcmp(arg, "--normalize-crlf") == 0) {
            opts->normalize_crlf = true;
            continue;
        }
        if (strcmp(arg, "--skip-empty") == 0) {
            opts->skip_empty = true;
            continue;
        }
        if (strcmp(arg, "--") == 0) {
            if (i + 1 < argc) {
                opts->input_path = argv[++i];
            }
            if (i + 1 < argc) {
                fprintf(stderr, "error: too many positional arguments\n");
                return BC_ERR_USAGE;
            }
            break;
        }
        if (arg[0] == '-' && arg[1] != '\0') {
            fprintf(stderr, "error: unknown option '%s'\n", arg);
            return BC_ERR_USAGE;
        }
        if (strcmp(opts->input_path, "-") != 0) {
            fprintf(stderr, "error: multiple input files specified\n");
            return BC_ERR_USAGE;
        }
        opts->input_path = arg;
    }

    if (opts->mode == BC_MODE_NONE) {
        fprintf(stderr, "error: --mode <stats|dedup|chunk|hash> is required\n");
        return BC_ERR_USAGE;
    }
    if (opts->mode == BC_MODE_CHUNK) {
        if ((opts->max_lines == 0u && opts->max_bytes == 0u) ||
            (opts->max_lines > 0u && opts->max_bytes > 0u)) {
            fprintf(stderr, "error: chunk mode requires exactly one of --lines or --bytes\n");
            return BC_ERR_USAGE;
        }
    }
    return BC_OK;
}

static FILE *open_input(const char *path) {
    if (strcmp(path, "-") == 0) {
#ifdef _WIN32
        _setmode(_fileno(stdin), _O_BINARY);
#endif
        return stdin;
    }
    return fopen(path, "rb");
}

static FILE *open_output(const char *path) {
    if (path == NULL || strcmp(path, "-") == 0) {
#ifdef _WIN32
        _setmode(_fileno(stdout), _O_BINARY);
#endif
        return stdout;
    }
    return fopen(path, "wb");
}

static int run_stats(const bc_cli_opts_t *opts, FILE *in, FILE *out) {
    bc_stats_t stats;
    bc_exit_code_t rc = bc_stats_stream(in, &stats);
    if (rc != BC_OK) {
        fprintf(stderr, "error: stats failed: %s\n", bc_status_string(rc));
        return (int)rc;
    }

    if (opts->json) {
        fprintf(out,
                "{\"input\":");
        print_json_escaped(out, opts->input_path);
        fprintf(out,
                ",\"total_bytes\":%llu,\"lines\":%llu,\"unique_bytes\":%u,"
                "\"ascii_bytes\":%llu,\"printable_bytes\":%llu,\"null_bytes\":%llu,"
                "\"min_byte\":%u,\"max_byte\":%u,\"most_common_byte\":%u,"
                "\"most_common_count\":%llu,\"entropy_bits\":%.6f}\n",
                (unsigned long long)stats.total_bytes,
                (unsigned long long)stats.line_count,
                (unsigned int)stats.unique_bytes,
                (unsigned long long)stats.ascii_bytes,
                (unsigned long long)stats.printable_bytes,
                (unsigned long long)stats.null_bytes,
                (unsigned int)stats.min_byte,
                (unsigned int)stats.max_byte,
                (unsigned int)stats.most_common_byte,
                (unsigned long long)stats.most_common_count,
                stats.entropy_bits);
    } else {
        fprintf(out,
                "input: %s\n"
                "bytes: %llu\n"
                "lines: %llu\n"
                "unique_bytes: %u\n"
                "ascii_bytes: %llu\n"
                "printable_bytes: %llu\n"
                "null_bytes: %llu\n"
                "min_byte: 0x%02x\n"
                "max_byte: 0x%02x\n"
                "most_common_byte: 0x%02x (%llu)\n"
                "shannon_entropy: %.6f bits/byte\n",
                opts->input_path,
                (unsigned long long)stats.total_bytes,
                (unsigned long long)stats.line_count,
                (unsigned int)stats.unique_bytes,
                (unsigned long long)stats.ascii_bytes,
                (unsigned long long)stats.printable_bytes,
                (unsigned long long)stats.null_bytes,
                (unsigned int)stats.min_byte,
                (unsigned int)stats.max_byte,
                (unsigned int)stats.most_common_byte,
                (unsigned long long)stats.most_common_count,
                stats.entropy_bits);
    }
    return BC_OK;
}

static int run_hash(const bc_cli_opts_t *opts, FILE *in, FILE *out) {
    uint64_t expected = 0u;
    if (opts->verify_hex != NULL) {
        if (!bc_parse_hex64(opts->verify_hex, &expected)) {
            fprintf(stderr, "error: invalid --verify digest (expected 16 hex digits)\n");
            return BC_ERR_FORMAT;
        }
    }

    uint64_t digest = 0u;
    uint64_t bytes = 0u;
    bc_exit_code_t rc = bc_fnv1a_stream(in, &digest, &bytes);
    if (rc != BC_OK) {
        fprintf(stderr, "error: hash failed: %s\n", bc_status_string(rc));
        return (int)rc;
    }

    char hex[17];
    bc_format_hex64(digest, hex);

    bool matched = (opts->verify_hex == NULL) || (digest == expected);

    if (opts->json) {
        fprintf(out, "{\"input\":");
        print_json_escaped(out, opts->input_path);
        fprintf(out, ",\"algorithm\":\"fnv1a-64\",\"hash\":\"%s\",\"bytes\":%llu",
                hex, (unsigned long long)bytes);
        if (opts->verify_hex != NULL) {
            fprintf(out, ",\"verified\":%s", matched ? "true" : "false");
        }
        fprintf(out, "}\n");
    } else if (opts->verify_hex != NULL) {
        fprintf(out, "%s  %s  %s\n", hex, opts->input_path, matched ? "OK" : "MISMATCH");
    } else {
        fprintf(out, "%s  %s\n", hex, opts->input_path);
    }

    return matched ? BC_OK : BC_ERR_VERIFY;
}

static int run_dedup(const bc_cli_opts_t *opts, FILE *in, FILE *out) {
    bc_dedup_opts_t dcfg;
    dcfg.ignore_case = opts->ignore_case;
    dcfg.normalize_crlf = opts->normalize_crlf;
    dcfg.skip_empty = opts->skip_empty;

    bc_dedup_result_t res;
    bc_exit_code_t rc = bc_dedup_stream(in, out, &dcfg, &res);
    if (rc != BC_OK) {
        fprintf(stderr, "error: dedup failed: %s\n", bc_status_string(rc));
        return (int)rc;
    }

    fprintf(stderr,
            "dedup: total_lines=%llu unique_lines=%llu duplicate_lines=%llu bytes_in=%llu bytes_out=%llu\n",
            (unsigned long long)res.total_lines,
            (unsigned long long)res.unique_lines,
            (unsigned long long)res.duplicate_lines,
            (unsigned long long)res.bytes_in,
            (unsigned long long)res.bytes_out);
    return BC_OK;
}

static int run_chunk(const bc_cli_opts_t *opts, FILE *in, FILE *out) {
    bc_chunk_opts_t ccfg;
    ccfg.out_dir = opts->out_dir;
    ccfg.prefix = opts->prefix;
    ccfg.max_lines = opts->max_lines;
    ccfg.max_bytes = opts->max_bytes;

    bc_chunk_result_t res;
    bc_exit_code_t rc = bc_chunk_stream(in, &ccfg, &res);
    if (rc != BC_OK) {
        fprintf(stderr, "error: chunk failed: %s\n", bc_status_string(rc));
        return (int)rc;
    }

    if (opts->json) {
        fprintf(out,
                "{\"input\":");
        print_json_escaped(out, opts->input_path);
        fprintf(out, ",\"chunk_count\":%llu,\"total_bytes\":%llu,\"total_lines\":%llu,\"chunks\":[",
                (unsigned long long)res.chunk_count,
                (unsigned long long)res.total_bytes,
                (unsigned long long)res.total_lines);
        for (size_t i = 0; i < (size_t)res.chunk_count; ++i) {
            char hex[17];
            bc_format_hex64(res.chunks[i].fnv1a64, hex);
            if (i > 0u) {
                fputc(',', out);
            }
            fprintf(out, "{\"index\":%llu,\"path\":", (unsigned long long)res.chunks[i].index);
            print_json_escaped(out, res.chunks[i].path);
            fprintf(out, ",\"bytes\":%llu,\"lines\":%llu,\"fnv1a64\":\"%s\"}",
                    (unsigned long long)res.chunks[i].bytes,
                    (unsigned long long)res.chunks[i].lines,
                    hex);
        }
        fprintf(out, "]}\n");
    } else {
        fprintf(out, "chunks: %llu total_bytes: %llu total_lines: %llu\n",
                (unsigned long long)res.chunk_count,
                (unsigned long long)res.total_bytes,
                (unsigned long long)res.total_lines);
        for (size_t i = 0; i < (size_t)res.chunk_count; ++i) {
            char hex[17];
            bc_format_hex64(res.chunks[i].fnv1a64, hex);
            fprintf(out, "  %s  bytes=%llu  lines=%llu  fnv1a64=%s\n",
                    res.chunks[i].path,
                    (unsigned long long)res.chunks[i].bytes,
                    (unsigned long long)res.chunks[i].lines,
                    hex);
        }
    }

    bc_chunk_result_free(&res);
    return BC_OK;
}

int main(int argc, char **argv) {
    bc_cli_opts_t opts;
    bc_exit_code_t parse_rc = parse_args(argc, argv, &opts);
    if (parse_rc != BC_OK) {
        return (int)parse_rc;
    }
    if (opts.show_help) {
        print_usage(stdout);
        return BC_OK;
    }
    if (opts.show_version) {
        printf("bytechop %s\n", BYTECHOP_VERSION);
        return BC_OK;
    }

    FILE *in = open_input(opts.input_path);
    if (in == NULL) {
        fprintf(stderr, "error: cannot open input '%s': %s\n", opts.input_path, strerror(errno));
        return BC_ERR_IO;
    }

    FILE *out = open_output(opts.output_path);
    if (out == NULL) {
        fprintf(stderr, "error: cannot open output '%s': %s\n", opts.output_path, strerror(errno));
        if (in != stdin) {
            fclose(in);
        }
        return BC_ERR_IO;
    }

    int code = BC_OK;
    switch (opts.mode) {
        case BC_MODE_STATS:
            code = run_stats(&opts, in, out);
            break;
        case BC_MODE_HASH:
            code = run_hash(&opts, in, out);
            break;
        case BC_MODE_DEDUP:
            code = run_dedup(&opts, in, out);
            break;
        case BC_MODE_CHUNK:
            code = run_chunk(&opts, in, out);
            break;
        default:
            code = BC_ERR_USAGE;
            break;
    }

    if (out != stdout && fclose(out) != 0 && code == BC_OK) {
        fprintf(stderr, "error: failed to close output '%s'\n", opts.output_path);
        code = BC_ERR_IO;
    }
    if (in != stdin) {
        fclose(in);
    }
    return code;
}
