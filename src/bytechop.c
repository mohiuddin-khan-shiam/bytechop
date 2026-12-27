#include "bytechop.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------- */
/* Helpers                                                                    */
/* -------------------------------------------------------------------------- */

const char *bc_status_string(bc_exit_code_t code) {
    switch (code) {
        case BC_OK:
            return "ok";
        case BC_ERR_USAGE:
            return "invalid usage";
        case BC_ERR_IO:
            return "i/o error";
        case BC_ERR_VERIFY:
            return "hash verification mismatch";
        case BC_ERR_NOMEM:
            return "out of memory or overflow";
        case BC_ERR_FORMAT:
            return "invalid format";
        default:
            return "unknown error";
    }
}

static uint8_t bc_ascii_lower(uint8_t c) {
    if (c >= 'A' && c <= 'Z') {
        return (uint8_t)(c + ('a' - 'A'));
    }
    return c;
}

static bool bc_is_printable_ascii(uint8_t c) {
    return (c >= 0x20u && c <= 0x7eu);
}

static bool bc_is_hex_digit(char c, uint8_t *out_val) {
    if (c >= '0' && c <= '9') {
        *out_val = (uint8_t)(c - '0');
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        *out_val = (uint8_t)(10 + (c - 'a'));
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        *out_val = (uint8_t)(10 + (c - 'A'));
        return true;
    }
    return false;
}

static bool bc_mul_u64_checked(uint64_t a, uint64_t b, uint64_t *out) {
    if (a == 0u || b == 0u) {
        *out = 0u;
        return true;
    }
    if (a > UINT64_MAX / b) {
        return false;
    }
    *out = a * b;
    return true;
}

/* -------------------------------------------------------------------------- */
/* FNV-1a 64-bit                                                              */
/* -------------------------------------------------------------------------- */

uint64_t bc_fnv1a_init(void) {
    return BYTECHOP_FNV1A_64_OFFSET_BASIS;
}

uint64_t bc_fnv1a_update(uint64_t hash, const void *data, size_t len) {
    const uint8_t *bytes = (const uint8_t *)data;
    if (bytes == NULL || len == 0u) {
        return hash;
    }
    for (size_t i = 0; i < len; ++i) {
        hash ^= (uint64_t)bytes[i];
        hash *= BYTECHOP_FNV1A_64_PRIME;
    }
    return hash;
}

uint64_t bc_fnv1a_buffer(const void *data, size_t len) {
    return bc_fnv1a_update(bc_fnv1a_init(), data, len);
}

bc_exit_code_t bc_fnv1a_stream(FILE *in, uint64_t *out_hash, uint64_t *out_bytes) {
    if (in == NULL || out_hash == NULL) {
        return BC_ERR_USAGE;
    }

    uint8_t *buf = (uint8_t *)malloc(BYTECHOP_IO_BUF_SIZE);
    if (buf == NULL) {
        return BC_ERR_NOMEM;
    }

    uint64_t hash = bc_fnv1a_init();
    uint64_t total = 0u;

    for (;;) {
        size_t n = fread(buf, 1u, BYTECHOP_IO_BUF_SIZE, in);
        if (n > 0u) {
            hash = bc_fnv1a_update(hash, buf, n);
            if (UINT64_MAX - total < (uint64_t)n) {
                free(buf);
                return BC_ERR_NOMEM;
            }
            total += (uint64_t)n;
        }
        if (n < BYTECHOP_IO_BUF_SIZE) {
            if (ferror(in)) {
                free(buf);
                return BC_ERR_IO;
            }
            break;
        }
    }

    free(buf);
    *out_hash = hash;
    if (out_bytes != NULL) {
        *out_bytes = total;
    }
    return BC_OK;
}

/* -------------------------------------------------------------------------- */
/* Parsing & formatting                                                       */
/* -------------------------------------------------------------------------- */

bool bc_format_hex64(uint64_t value, char out[17]) {
    if (out == NULL) {
        return false;
    }
    static const char hex[] = "0123456789abcdef";
    for (int i = 15; i >= 0; --i) {
        out[i] = hex[value & 0xfu];
        value >>= 4u;
    }
    out[16] = '\0';
    return true;
}

bool bc_parse_hex64(const char *text, uint64_t *out_value) {
    if (text == NULL || out_value == NULL) {
        return false;
    }
    /* Skip optional 0x / 0X prefix */
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text += 2;
    }
    size_t len = strlen(text);
    if (len != 16u) {
        return false;
    }
    uint64_t acc = 0u;
    for (size_t i = 0; i < 16u; ++i) {
        uint8_t nib = 0u;
        if (!bc_is_hex_digit(text[i], &nib)) {
            return false;
        }
        acc = (acc << 4u) | (uint64_t)nib;
    }
    *out_value = acc;
    return true;
}

bool bc_parse_u64(const char *text, uint64_t *out_value) {
    if (text == NULL || out_value == NULL || text[0] == '\0') {
        return false;
    }
    uint64_t acc = 0u;
    for (size_t i = 0; text[i] != '\0'; ++i) {
        char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        uint64_t digit = (uint64_t)(c - '0');
        if (acc > (UINT64_MAX - digit) / 10u) {
            return false;
        }
        acc = acc * 10u + digit;
    }
    *out_value = acc;
    return true;
}

bool bc_parse_size(const char *text, uint64_t *out_value) {
    if (text == NULL || out_value == NULL || text[0] == '\0') {
        return false;
    }
    size_t len = strlen(text);
    uint64_t multiplier = 1u;
    size_t num_len = len;
    char suffix = text[len - 1u];

    if (suffix == 'B' || suffix == 'b') {
        if (len >= 2u) {
            char prev = text[len - 2u];
            if (prev < '0' || prev > '9') {
                suffix = prev;
                num_len = len - 2u;
            } else {
                num_len = len - 1u;
            }
        } else {
            return false;
        }
    } else if (suffix < '0' || suffix > '9') {
        num_len = len - 1u;
    }

    if (num_len == 0u) {
        return false;
    }

    if (num_len != len) {
        switch (suffix) {
            case 'B':
            case 'b':
                multiplier = 1u;
                break;
            case 'K':
            case 'k':
                multiplier = UINT64_C(1024);
                break;
            case 'M':
            case 'm':
                multiplier = UINT64_C(1024) * UINT64_C(1024);
                break;
            case 'G':
            case 'g':
                multiplier = UINT64_C(1024) * UINT64_C(1024) * UINT64_C(1024);
                break;
            default:
                return false;
        }
    }

    uint64_t base = 0u;
    for (size_t i = 0; i < num_len; ++i) {
        char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        uint64_t digit = (uint64_t)(c - '0');
        if (base > (UINT64_MAX - digit) / 10u) {
            return false;
        }
        base = base * 10u + digit;
    }

    return bc_mul_u64_checked(base, multiplier, out_value);
}

/* -------------------------------------------------------------------------- */
/* Stats & Shannon entropy                                                    */
/* -------------------------------------------------------------------------- */

void bc_stats_init(bc_stats_t *stats) {
    if (stats == NULL) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    stats->ends_with_newline = true;
}

void bc_stats_update(bc_stats_t *stats, const uint8_t *data, size_t len) {
    if (stats == NULL || data == NULL || len == 0u) {
        return;
    }
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = data[i];
        stats->freq[b]++;
        stats->total_bytes++;
        if (b == '\n') {
            stats->line_count++;
        }
        if (b < 0x80u) {
            stats->ascii_bytes++;
        }
        if (bc_is_printable_ascii(b) || b == '\n' || b == '\r' || b == '\t') {
            stats->printable_bytes++;
        }
        if (b == 0x00u) {
            stats->null_bytes++;
        }
    }
    stats->ends_with_newline = (data[len - 1u] == '\n');
}

void bc_stats_finalize(bc_stats_t *stats) {
    if (stats == NULL) {
        return;
    }
    if (stats->total_bytes == 0u) {
        stats->unique_bytes = 0u;
        stats->min_byte = 0u;
        stats->max_byte = 0u;
        stats->most_common_byte = 0u;
        stats->most_common_count = 0u;
        stats->entropy_bits = 0.0;
        return;
    }

    if (!stats->ends_with_newline) {
        stats->line_count++;
    }

    double total = (double)stats->total_bytes;
    double entropy = 0.0;
    bool found_min = false;

    stats->unique_bytes = 0u;
    stats->most_common_count = 0u;
    stats->most_common_byte = 0u;
    stats->min_byte = 0u;
    stats->max_byte = 0u;

    for (unsigned int b = 0; b < 256u; ++b) {
        uint64_t count = stats->freq[b];
        if (count == 0u) {
            continue;
        }
        stats->unique_bytes++;
        if (!found_min) {
            stats->min_byte = (uint8_t)b;
            found_min = true;
        }
        stats->max_byte = (uint8_t)b;
        if (count > stats->most_common_count) {
            stats->most_common_count = count;
            stats->most_common_byte = (uint8_t)b;
        }
        double p = (double)count / total;
        entropy -= p * log2(p);
    }

    if (entropy < 0.0) {
        entropy = 0.0;
    }
    stats->entropy_bits = entropy;
}

bc_exit_code_t bc_stats_stream(FILE *in, bc_stats_t *stats) {
    if (in == NULL || stats == NULL) {
        return BC_ERR_USAGE;
    }
    uint8_t *buf = (uint8_t *)malloc(BYTECHOP_IO_BUF_SIZE);
    if (buf == NULL) {
        return BC_ERR_NOMEM;
    }

    bc_stats_init(stats);

    for (;;) {
        size_t n = fread(buf, 1u, BYTECHOP_IO_BUF_SIZE, in);
        if (n > 0u) {
            bc_stats_update(stats, buf, n);
        }
        if (n < BYTECHOP_IO_BUF_SIZE) {
            if (ferror(in)) {
                free(buf);
                return BC_ERR_IO;
            }
            break;
        }
    }

    free(buf);
    bc_stats_finalize(stats);
    return BC_OK;
}

/* -------------------------------------------------------------------------- */
/* Streaming duplicate-line deduplicator                                      */
/* -------------------------------------------------------------------------- */

typedef struct bc_line_entry {
    uint64_t hash;
    uint8_t *data;
    size_t len;
    bool occupied;
} bc_line_entry_t;

typedef struct bc_lineset {
    bc_line_entry_t *slots;
    size_t cap;
    size_t count;
} bc_lineset_t;

typedef struct bc_bytebuf {
    uint8_t *data;
    size_t len;
    size_t cap;
} bc_bytebuf_t;

static void bc_bytebuf_free(bc_bytebuf_t *bb) {
    if (bb != NULL) {
        free(bb->data);
        bb->data = NULL;
        bb->len = 0u;
        bb->cap = 0u;
    }
}

static bool bc_bytebuf_push(bc_bytebuf_t *bb, uint8_t b) {
    if (bb->len == bb->cap) {
        size_t new_cap = (bb->cap == 0u) ? 256u : bb->cap;
        if (bb->cap != 0u) {
            if (new_cap > SIZE_MAX / 2u) {
                return false;
            }
            new_cap *= 2u;
        }
        uint8_t *next = (uint8_t *)realloc(bb->data, new_cap);
        if (next == NULL) {
            return false;
        }
        bb->data = next;
        bb->cap = new_cap;
    }
    bb->data[bb->len++] = b;
    return true;
}

static void bc_lineset_free(bc_lineset_t *set) {
    if (set == NULL) {
        return;
    }
    if (set->slots != NULL) {
        for (size_t i = 0; i < set->cap; ++i) {
            free(set->slots[i].data);
        }
        free(set->slots);
    }
    set->slots = NULL;
    set->cap = 0u;
    set->count = 0u;
}

static bool bc_lineset_grow(bc_lineset_t *set) {
    size_t new_cap = (set->cap == 0u) ? 256u : set->cap;
    if (set->cap != 0u) {
        if (new_cap > SIZE_MAX / 2u) {
            return false;
        }
        new_cap *= 2u;
    }
    if (new_cap > SIZE_MAX / sizeof(bc_line_entry_t)) {
        return false;
    }
    bc_line_entry_t *new_slots = (bc_line_entry_t *)calloc(new_cap, sizeof(bc_line_entry_t));
    if (new_slots == NULL) {
        return false;
    }

    size_t mask = new_cap - 1u;
    for (size_t i = 0; i < set->cap; ++i) {
        if (!set->slots[i].occupied) {
            continue;
        }
        size_t idx = (size_t)set->slots[i].hash & mask;
        while (new_slots[idx].occupied) {
            idx = (idx + 1u) & mask;
        }
        new_slots[idx] = set->slots[i];
    }

    free(set->slots);
    set->slots = new_slots;
    set->cap = new_cap;
    return true;
}

static bc_exit_code_t bc_lineset_insert(bc_lineset_t *set, const uint8_t *key, size_t len,
                                        uint64_t hash, bool *out_inserted) {
    if (set->cap == 0u || (set->count + 1u) * 10u >= set->cap * 7u) {
        if (!bc_lineset_grow(set)) {
            return BC_ERR_NOMEM;
        }
    }

    size_t mask = set->cap - 1u;
    size_t idx = (size_t)hash & mask;
    while (set->slots[idx].occupied) {
        bc_line_entry_t *e = &set->slots[idx];
        if (e->hash == hash && e->len == len) {
            if (len == 0u || memcmp(e->data, key, len) == 0) {
                *out_inserted = false;
                return BC_OK;
            }
        }
        idx = (idx + 1u) & mask;
    }

    uint8_t *copy = NULL;
    if (len > 0u) {
        copy = (uint8_t *)malloc(len);
        if (copy == NULL) {
            return BC_ERR_NOMEM;
        }
        memcpy(copy, key, len);
    }

    set->slots[idx].hash = hash;
    set->slots[idx].data = copy;
    set->slots[idx].len = len;
    set->slots[idx].occupied = true;
    set->count++;
    *out_inserted = true;
    return BC_OK;
}

static bc_exit_code_t bc_process_dedup_line(bc_lineset_t *set, bc_bytebuf_t *raw_line,
                                            bc_bytebuf_t *norm_buf, bool has_lf,
                                            const bc_dedup_opts_t *opts, FILE *out,
                                            bc_dedup_result_t *result) {
    size_t key_len = raw_line->len;
    bool stripped_cr = false;

    if (opts->normalize_crlf && key_len > 0u && raw_line->data[key_len - 1u] == '\r') {
        key_len--;
        stripped_cr = true;
    }

    if (opts->skip_empty && key_len == 0u) {
        return BC_OK;
    }

    result->total_lines++;

    const uint8_t *key_ptr = raw_line->data;
    if (opts->ignore_case) {
        norm_buf->len = 0u;
        for (size_t i = 0; i < key_len; ++i) {
            if (!bc_bytebuf_push(norm_buf, bc_ascii_lower(raw_line->data[i]))) {
                return BC_ERR_NOMEM;
            }
        }
        key_ptr = norm_buf->data;
    }

    uint64_t hash = bc_fnv1a_buffer(key_ptr, key_len);
    bool inserted = false;
    bc_exit_code_t rc = bc_lineset_insert(set, key_ptr, key_len, hash, &inserted);
    if (rc != BC_OK) {
        return rc;
    }

    if (!inserted) {
        result->duplicate_lines++;
        return BC_OK;
    }

    result->unique_lines++;
    size_t write_len = stripped_cr ? key_len : raw_line->len;
    if (write_len > 0u) {
        if (fwrite(raw_line->data, 1u, write_len, out) != write_len) {
            return BC_ERR_IO;
        }
        result->bytes_out += (uint64_t)write_len;
    }
    if (has_lf) {
        uint8_t lf = '\n';
        if (fwrite(&lf, 1u, 1u, out) != 1u) {
            return BC_ERR_IO;
        }
        result->bytes_out++;
    }
    return BC_OK;
}

bc_exit_code_t bc_dedup_stream(FILE *in, FILE *out, const bc_dedup_opts_t *opts,
                               bc_dedup_result_t *result) {
    if (in == NULL || out == NULL || result == NULL) {
        return BC_ERR_USAGE;
    }

    bc_dedup_opts_t default_opts;
    default_opts.ignore_case = false;
    default_opts.normalize_crlf = false;
    default_opts.skip_empty = false;
    const bc_dedup_opts_t *cfg = (opts != NULL) ? opts : &default_opts;

    memset(result, 0, sizeof(*result));

    uint8_t *io_buf = (uint8_t *)malloc(BYTECHOP_IO_BUF_SIZE);
    if (io_buf == NULL) {
        return BC_ERR_NOMEM;
    }

    bc_lineset_t seen = {NULL, 0u, 0u};
    bc_bytebuf_t line = {NULL, 0u, 0u};
    bc_bytebuf_t norm = {NULL, 0u, 0u};
    bc_exit_code_t rc = BC_OK;

    for (;;) {
        size_t n = fread(io_buf, 1u, BYTECHOP_IO_BUF_SIZE, in);
        if (n > 0u) {
            result->bytes_in += (uint64_t)n;
            for (size_t i = 0; i < n; ++i) {
                uint8_t b = io_buf[i];
                if (b == '\n') {
                    rc = bc_process_dedup_line(&seen, &line, &norm, true, cfg, out, result);
                    if (rc != BC_OK) {
                        goto cleanup;
                    }
                    line.len = 0u;
                } else {
                    if (!bc_bytebuf_push(&line, b)) {
                        rc = BC_ERR_NOMEM;
                        goto cleanup;
                    }
                }
            }
        }
        if (n < BYTECHOP_IO_BUF_SIZE) {
            if (ferror(in)) {
                rc = BC_ERR_IO;
                goto cleanup;
            }
            break;
        }
    }

    if (line.len > 0u) {
        rc = bc_process_dedup_line(&seen, &line, &norm, false, cfg, out, result);
    }

    if (rc == BC_OK && fflush(out) != 0) {
        rc = BC_ERR_IO;
    }

cleanup:
    bc_bytebuf_free(&norm);
    bc_bytebuf_free(&line);
    bc_lineset_free(&seen);
    free(io_buf);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Streaming chunker                                                          */
/* -------------------------------------------------------------------------- */

void bc_chunk_result_free(bc_chunk_result_t *result) {
    if (result == NULL) {
        return;
    }
    free(result->chunks);
    result->chunks = NULL;
    result->chunk_count = 0u;
    result->chunks_cap = 0u;
    result->total_bytes = 0u;
    result->total_lines = 0u;
}

static bool bc_build_chunk_path(const char *out_dir, const char *prefix, uint64_t index,
                                char out_path[1024]) {
    int written = 0;
    if (out_dir != NULL && out_dir[0] != '\0') {
        size_t dlen = strlen(out_dir);
        char last = out_dir[dlen - 1u];
        if (last == '/' || last == '\\') {
            written = snprintf(out_path, 1024, "%s%s_%04llu.chunk", out_dir, prefix,
                               (unsigned long long)index);
        } else {
            written = snprintf(out_path, 1024, "%s/%s_%04llu.chunk", out_dir, prefix,
                               (unsigned long long)index);
        }
    } else {
        written = snprintf(out_path, 1024, "%s_%04llu.chunk", prefix,
                           (unsigned long long)index);
    }
    return (written > 0 && written < 1024);
}

static bc_exit_code_t bc_append_chunk_info(bc_chunk_result_t *result,
                                           const bc_chunk_info_t *info) {
    if (result->chunk_count == result->chunks_cap) {
        size_t new_cap = (result->chunks_cap == 0u) ? 16u : result->chunks_cap;
        if (result->chunks_cap != 0u) {
            if (new_cap > SIZE_MAX / 2u) {
                return BC_ERR_NOMEM;
            }
            new_cap *= 2u;
        }
        if (new_cap > SIZE_MAX / sizeof(bc_chunk_info_t)) {
            return BC_ERR_NOMEM;
        }
        bc_chunk_info_t *next =
            (bc_chunk_info_t *)realloc(result->chunks, new_cap * sizeof(bc_chunk_info_t));
        if (next == NULL) {
            return BC_ERR_NOMEM;
        }
        result->chunks = next;
        result->chunks_cap = new_cap;
    }
    result->chunks[(size_t)result->chunk_count] = *info;
    result->chunk_count++;
    return BC_OK;
}

static bc_exit_code_t bc_close_active_chunk(FILE **fp, bc_chunk_info_t *cur,
                                            bool last_ended_with_lf,
                                            bc_chunk_result_t *result) {
    if (*fp == NULL) {
        return BC_OK;
    }
    bc_exit_code_t rc = BC_OK;
    if (fclose(*fp) != 0) {
        rc = BC_ERR_IO;
    }
    *fp = NULL;

    if (cur->bytes > 0u && !last_ended_with_lf) {
        cur->lines++;
        result->total_lines++;
    }
    if (rc == BC_OK) {
        rc = bc_append_chunk_info(result, cur);
    }
    return rc;
}

bc_exit_code_t bc_chunk_stream(FILE *in, const bc_chunk_opts_t *opts,
                               bc_chunk_result_t *result) {
    if (in == NULL || opts == NULL || result == NULL) {
        return BC_ERR_USAGE;
    }
    if ((opts->max_lines == 0u && opts->max_bytes == 0u) ||
        (opts->max_lines > 0u && opts->max_bytes > 0u)) {
        return BC_ERR_USAGE;
    }

    const char *prefix = (opts->prefix != NULL && opts->prefix[0] != '\0')
                             ? opts->prefix
                             : "chunk";

    memset(result, 0, sizeof(*result));

    uint8_t *buf = (uint8_t *)malloc(BYTECHOP_IO_BUF_SIZE);
    if (buf == NULL) {
        return BC_ERR_NOMEM;
    }

    FILE *cur_fp = NULL;
    bc_chunk_info_t cur;
    memset(&cur, 0, sizeof(cur));
    uint64_t next_index = 1u;
    bool cur_ends_lf = true;
    bc_exit_code_t rc = BC_OK;

    for (;;) {
        size_t n = fread(buf, 1u, BYTECHOP_IO_BUF_SIZE, in);
        if (n > 0u) {
            size_t pos = 0u;
            while (pos < n) {
                if (cur_fp == NULL) {
                    memset(&cur, 0, sizeof(cur));
                    cur.index = next_index++;
                    cur.fnv1a64 = bc_fnv1a_init();
                    cur_ends_lf = true;
                    if (!bc_build_chunk_path(opts->out_dir, prefix, cur.index, cur.path)) {
                        rc = BC_ERR_USAGE;
                        goto cleanup;
                    }
                    cur_fp = fopen(cur.path, "wb");
                    if (cur_fp == NULL) {
                        rc = BC_ERR_IO;
                        goto cleanup;
                    }
                }

                if (opts->max_bytes > 0u) {
                    uint64_t remaining_chunk = opts->max_bytes - cur.bytes;
                    size_t avail = n - pos;
                    size_t take = (remaining_chunk < (uint64_t)avail)
                                      ? (size_t)remaining_chunk
                                      : avail;
                    if (fwrite(buf + pos, 1u, take, cur_fp) != take) {
                        rc = BC_ERR_IO;
                        goto cleanup;
                    }
                    for (size_t j = 0; j < take; ++j) {
                        if (buf[pos + j] == '\n') {
                            cur.lines++;
                            result->total_lines++;
                        }
                    }
                    cur.fnv1a64 = bc_fnv1a_update(cur.fnv1a64, buf + pos, take);
                    cur.bytes += (uint64_t)take;
                    result->total_bytes += (uint64_t)take;
                    cur_ends_lf = (buf[pos + take - 1u] == '\n');
                    pos += take;

                    if (cur.bytes >= opts->max_bytes) {
                        rc = bc_close_active_chunk(&cur_fp, &cur, cur_ends_lf, result);
                        if (rc != BC_OK) {
                            goto cleanup;
                        }
                    }
                } else {
                    /* Line-based chunking */
                    size_t avail = n - pos;
                    const uint8_t *lf = (const uint8_t *)memchr(buf + pos, '\n', avail);
                    size_t take = (lf != NULL) ? (size_t)(lf - (buf + pos)) + 1u : avail;
                    if (fwrite(buf + pos, 1u, take, cur_fp) != take) {
                        rc = BC_ERR_IO;
                        goto cleanup;
                    }
                    cur.fnv1a64 = bc_fnv1a_update(cur.fnv1a64, buf + pos, take);
                    cur.bytes += (uint64_t)take;
                    result->total_bytes += (uint64_t)take;
                    cur_ends_lf = (buf[pos + take - 1u] == '\n');
                    pos += take;

                    if (lf != NULL) {
                        cur.lines++;
                        result->total_lines++;
                        if (cur.lines >= opts->max_lines) {
                            rc = bc_close_active_chunk(&cur_fp, &cur, true, result);
                            if (rc != BC_OK) {
                                goto cleanup;
                            }
                        }
                    }
                }
            }
        }
        if (n < BYTECHOP_IO_BUF_SIZE) {
            if (ferror(in)) {
                rc = BC_ERR_IO;
                goto cleanup;
            }
            break;
        }
    }

    if (cur_fp != NULL) {
        rc = bc_close_active_chunk(&cur_fp, &cur, cur_ends_lf, result);
    }

cleanup:
    if (cur_fp != NULL) {
        fclose(cur_fp);
    }
    free(buf);
    if (rc != BC_OK) {
        bc_chunk_result_free(result);
    }
    return rc;
}
