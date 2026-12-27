#include "bytechop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(expr)                                                                 \
    do {                                                                            \
        if (!(expr)) {                                                              \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);         \
            g_failed++;                                                             \
            return;                                                                 \
        }                                                                           \
    } while (0)

static FILE *make_temp_file_with(const void *data, size_t len) {
    FILE *fp = tmpfile();
    if (fp == NULL) {
        return NULL;
    }
    if (len > 0u) {
        if (fwrite(data, 1u, len, fp) != len) {
            fclose(fp);
            return NULL;
        }
    }
    rewind(fp);
    return fp;
}

static size_t read_all_file(FILE *fp, uint8_t *buf, size_t cap) {
    rewind(fp);
    return fread(buf, 1u, cap, fp);
}

static void test_fnv1a_vectors(void) {
    /* Standard FNV-1a 64-bit reference test vectors */
    CHECK(bc_fnv1a_buffer("", 0u) == UINT64_C(0xcbf29ce484222325));
    CHECK(bc_fnv1a_buffer("a", 1u) == UINT64_C(0xaf63dc4c8601ec8c));
    CHECK(bc_fnv1a_buffer("foobar", 6u) == UINT64_C(0x85944171f73967e8));

    /* Incremental update must match single-shot buffer hash */
    uint64_t h = bc_fnv1a_init();
    h = bc_fnv1a_update(h, "foo", 3u);
    h = bc_fnv1a_update(h, "bar", 3u);
    CHECK(h == UINT64_C(0x85944171f73967e8));

    FILE *fp = make_temp_file_with("foobar", 6u);
    CHECK(fp != NULL);
    uint64_t stream_h = 0u;
    uint64_t bytes = 0u;
    CHECK(bc_fnv1a_stream(fp, &stream_h, &bytes) == BC_OK);
    CHECK(stream_h == UINT64_C(0x85944171f73967e8));
    CHECK(bytes == 6u);
    fclose(fp);
    g_passed++;
}

static void test_hex_and_size_parsers(void) {
    char hex[17];
    CHECK(bc_format_hex64(UINT64_C(0x85944171f73967e8), hex));
    CHECK(strcmp(hex, "85944171f73967e8") == 0);

    uint64_t parsed = 0u;
    CHECK(bc_parse_hex64("85944171F73967E8", &parsed));
    CHECK(parsed == UINT64_C(0x85944171f73967e8));
    CHECK(bc_parse_hex64("0x85944171f73967e8", &parsed));
    CHECK(parsed == UINT64_C(0x85944171f73967e8));
    CHECK(!bc_parse_hex64("1234", &parsed));
    CHECK(!bc_parse_hex64("zzzzzzzzzzzzzzzz", &parsed));

    uint64_t sz = 0u;
    CHECK(bc_parse_size("512", &sz) && sz == 512u);
    CHECK(bc_parse_size("4K", &sz) && sz == 4096u);
    CHECK(bc_parse_size("2MB", &sz) && sz == UINT64_C(2) * 1024u * 1024u);
    CHECK(bc_parse_size("1g", &sz) && sz == UINT64_C(1024) * 1024u * 1024u);
    CHECK(!bc_parse_size("", &sz));
    CHECK(!bc_parse_size("K", &sz));
    CHECK(!bc_parse_size("10X", &sz));
    CHECK(!bc_parse_size("999999999999999999999G", &sz));

    uint64_t n = 0u;
    CHECK(bc_parse_u64("42", &n) && n == 42u);
    CHECK(!bc_parse_u64("-1", &n));
    CHECK(!bc_parse_u64("12a", &n));
    g_passed++;
}

static void test_stats_and_entropy(void) {
    /* Empty stream */
    bc_stats_t s;
    FILE *empty = make_temp_file_with("", 0u);
    CHECK(empty != NULL);
    CHECK(bc_stats_stream(empty, &s) == BC_OK);
    CHECK(s.total_bytes == 0u);
    CHECK(s.line_count == 0u);
    CHECK(s.unique_bytes == 0u);
    CHECK(s.entropy_bits == 0.0);
    fclose(empty);

    /* Constant bytes -> entropy 0.0 */
    uint8_t zeros[64];
    memset(zeros, 'A', sizeof(zeros));
    bc_stats_init(&s);
    bc_stats_update(&s, zeros, sizeof(zeros));
    bc_stats_finalize(&s);
    CHECK(s.total_bytes == 64u);
    CHECK(s.unique_bytes == 1u);
    CHECK(s.line_count == 1u);
    CHECK(fabs(s.entropy_bits - 0.0) < 1e-9);

    /* Uniform 256 bytes -> entropy 8.0 */
    uint8_t all_bytes[256];
    for (int i = 0; i < 256; ++i) {
        all_bytes[i] = (uint8_t)i;
    }
    bc_stats_init(&s);
    bc_stats_update(&s, all_bytes, sizeof(all_bytes));
    bc_stats_finalize(&s);
    CHECK(s.unique_bytes == 256u);
    CHECK(s.null_bytes == 1u);
    CHECK(s.min_byte == 0u && s.max_byte == 255u);
    CHECK(fabs(s.entropy_bits - 8.0) < 1e-9);

    /* Balanced two symbols -> entropy 1.0 */
    const uint8_t coin[] = "01010101\n";
    bc_stats_init(&s);
    bc_stats_update(&s, coin, 8u);
    bc_stats_finalize(&s);
    CHECK(fabs(s.entropy_bits - 1.0) < 1e-9);
    g_passed++;
}

static void test_dedup_basic_and_options(void) {
    const char *input = "alpha\nbeta\nalpha\ngamma\nbeta\n";
    FILE *in = make_temp_file_with(input, strlen(input));
    FILE *out = tmpfile();
    CHECK(in != NULL && out != NULL);

    bc_dedup_result_t res;
    CHECK(bc_dedup_stream(in, out, NULL, &res) == BC_OK);
    CHECK(res.total_lines == 5u);
    CHECK(res.unique_lines == 3u);
    CHECK(res.duplicate_lines == 2u);

    uint8_t buf[256];
    size_t n = read_all_file(out, buf, sizeof(buf) - 1u);
    buf[n] = '\0';
    CHECK(strcmp((char *)buf, "alpha\nbeta\ngamma\n") == 0);
    fclose(in);
    fclose(out);

    /* Case-insensitive + CRLF normalization + skip empty */
    const char *input2 = "Hello\r\nhello\n\nWORLD\r\nworld";
    in = make_temp_file_with(input2, strlen(input2));
    out = tmpfile();
    CHECK(in != NULL && out != NULL);

    bc_dedup_opts_t opts;
    opts.ignore_case = true;
    opts.normalize_crlf = true;
    opts.skip_empty = true;
    CHECK(bc_dedup_stream(in, out, &opts, &res) == BC_OK);
    CHECK(res.total_lines == 4u);
    CHECK(res.unique_lines == 2u);
    CHECK(res.duplicate_lines == 2u);

    n = read_all_file(out, buf, sizeof(buf) - 1u);
    buf[n] = '\0';
    CHECK(strcmp((char *)buf, "Hello\nWORLD\n") == 0);
    fclose(in);
    fclose(out);
    g_passed++;
}

static void test_dedup_long_lines_and_resize(void) {
    /* Force hash-table resizing across 1000 distinct lines and a very long line */
    FILE *in = tmpfile();
    FILE *out = tmpfile();
    CHECK(in != NULL && out != NULL);

    char line[64];
    for (int i = 0; i < 600; ++i) {
        int w = snprintf(line, sizeof(line), "event_record_%04d_payload\n", i % 300);
        CHECK(w > 0 && fwrite(line, 1u, (size_t)w, in) == (size_t)w);
    }

    size_t big_len = 10000u;
    char *big = (char *)malloc(big_len);
    CHECK(big != NULL);
    memset(big, 'Z', big_len);
    CHECK(fwrite(big, 1u, big_len, in) == big_len);
    CHECK(fputc('\n', in) == '\n');
    CHECK(fwrite(big, 1u, big_len, in) == big_len); /* duplicate long line, no trailing LF */
    free(big);

    rewind(in);
    bc_dedup_result_t res;
    CHECK(bc_dedup_stream(in, out, NULL, &res) == BC_OK);
    CHECK(res.total_lines == 602u);
    CHECK(res.unique_lines == 301u);
    CHECK(res.duplicate_lines == 301u);

    fclose(in);
    fclose(out);
    g_passed++;
}

static void test_chunk_by_lines_and_bytes(void) {
    const char *data = "L1\nL2\nL3\nL4\nL5\n";
    FILE *in = make_temp_file_with(data, strlen(data));
    CHECK(in != NULL);

    bc_chunk_opts_t opts;
    opts.out_dir = NULL;
    opts.prefix = "test_bytechop_lines";
    opts.max_lines = 2u;
    opts.max_bytes = 0u;

    bc_chunk_result_t res;
    CHECK(bc_chunk_stream(in, &opts, &res) == BC_OK);
    CHECK(res.chunk_count == 3u);
    CHECK(res.total_lines == 5u);
    CHECK(res.total_bytes == strlen(data));
    CHECK(res.chunks[0].lines == 2u);
    CHECK(res.chunks[1].lines == 2u);
    CHECK(res.chunks[2].lines == 1u);
    for (size_t i = 0; i < (size_t)res.chunk_count; ++i) {
        remove(res.chunks[i].path);
    }
    bc_chunk_result_free(&res);

    /* Exact multiple byte chunking (15 bytes / 5 bytes = 3 chunks) */
    rewind(in);
    opts.prefix = "test_bytechop_bytes";
    opts.max_lines = 0u;
    opts.max_bytes = 5u;
    CHECK(bc_chunk_stream(in, &opts, &res) == BC_OK);
    CHECK(res.chunk_count == 3u);
    CHECK(res.total_bytes == 15u);
    for (size_t i = 0; i < (size_t)res.chunk_count; ++i) {
        CHECK(res.chunks[i].bytes == 5u);
        remove(res.chunks[i].path);
    }
    bc_chunk_result_free(&res);

    /* Empty input -> 0 chunks */
    FILE *empty = make_temp_file_with("", 0u);
    CHECK(empty != NULL);
    CHECK(bc_chunk_stream(empty, &opts, &res) == BC_OK);
    CHECK(res.chunk_count == 0u);
    bc_chunk_result_free(&res);
    fclose(empty);
    fclose(in);
    g_passed++;
}

int main(void) {
    test_fnv1a_vectors();
    test_hex_and_size_parsers();
    test_stats_and_entropy();
    test_dedup_basic_and_options();
    test_dedup_long_lines_and_resize();
    test_chunk_by_lines_and_bytes();

    printf("bytechop unit tests: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
