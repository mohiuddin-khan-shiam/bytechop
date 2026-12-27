#ifndef BYTECHOP_H
#define BYTECHOP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BYTECHOP_VERSION "1.0.0"
#define BYTECHOP_FNV1A_64_OFFSET_BASIS UINT64_C(0xcbf29ce484222325)
#define BYTECHOP_FNV1A_64_PRIME UINT64_C(0x100000001b3)
#define BYTECHOP_IO_BUF_SIZE ((size_t)65536u)

typedef enum bc_exit_code {
    BC_OK = 0,
    BC_ERR_USAGE = 1,
    BC_ERR_IO = 2,
    BC_ERR_VERIFY = 3,
    BC_ERR_NOMEM = 4,
    BC_ERR_FORMAT = 5
} bc_exit_code_t;

typedef enum bc_mode {
    BC_MODE_NONE = 0,
    BC_MODE_STATS,
    BC_MODE_DEDUP,
    BC_MODE_CHUNK,
    BC_MODE_HASH
} bc_mode_t;

typedef struct bc_stats {
    uint64_t freq[256];
    uint64_t total_bytes;
    uint64_t line_count;
    uint64_t ascii_bytes;
    uint64_t printable_bytes;
    uint64_t null_bytes;
    uint32_t unique_bytes;
    uint8_t min_byte;
    uint8_t max_byte;
    uint8_t most_common_byte;
    uint64_t most_common_count;
    double entropy_bits;
    bool ends_with_newline;
} bc_stats_t;

typedef struct bc_dedup_opts {
    bool ignore_case;
    bool normalize_crlf;
    bool skip_empty;
} bc_dedup_opts_t;

typedef struct bc_dedup_result {
    uint64_t total_lines;
    uint64_t unique_lines;
    uint64_t duplicate_lines;
    uint64_t bytes_in;
    uint64_t bytes_out;
} bc_dedup_result_t;

typedef struct bc_chunk_opts {
    const char *out_dir;
    const char *prefix;
    uint64_t max_lines; /* 0 = disabled */
    uint64_t max_bytes; /* 0 = disabled */
} bc_chunk_opts_t;

typedef struct bc_chunk_info {
    uint64_t index;
    uint64_t bytes;
    uint64_t lines;
    uint64_t fnv1a64;
    char path[1024];
} bc_chunk_info_t;

typedef struct bc_chunk_result {
    uint64_t chunk_count;
    uint64_t total_bytes;
    uint64_t total_lines;
    bc_chunk_info_t *chunks;
    size_t chunks_cap;
} bc_chunk_result_t;

/* Status helper */
const char *bc_status_string(bc_exit_code_t code);

/* FNV-1a 64-bit hashing */
uint64_t bc_fnv1a_init(void);
uint64_t bc_fnv1a_update(uint64_t hash, const void *data, size_t len);
uint64_t bc_fnv1a_buffer(const void *data, size_t len);
bc_exit_code_t bc_fnv1a_stream(FILE *in, uint64_t *out_hash, uint64_t *out_bytes);

/* Safe formatting and parsing */
bool bc_format_hex64(uint64_t value, char out[17]);
bool bc_parse_hex64(const char *text, uint64_t *out_value);
bool bc_parse_size(const char *text, uint64_t *out_value);
bool bc_parse_u64(const char *text, uint64_t *out_value);

/* Byte-frequency and Shannon-entropy analyzer */
void bc_stats_init(bc_stats_t *stats);
void bc_stats_update(bc_stats_t *stats, const uint8_t *data, size_t len);
void bc_stats_finalize(bc_stats_t *stats);
bc_exit_code_t bc_stats_stream(FILE *in, bc_stats_t *stats);

/* Streaming duplicate-line deduplicator */
bc_exit_code_t bc_dedup_stream(FILE *in, FILE *out, const bc_dedup_opts_t *opts,
                               bc_dedup_result_t *result);

/* Streaming chunker by lines or bytes */
bc_exit_code_t bc_chunk_stream(FILE *in, const bc_chunk_opts_t *opts,
                               bc_chunk_result_t *result);
void bc_chunk_result_free(bc_chunk_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* BYTECHOP_H */
