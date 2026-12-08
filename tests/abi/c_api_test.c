#include "memguard/memguard.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Keep API calls inside checks active in optimized builds where NDEBUG is set. */
#undef assert
#define assert(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #expression); \
        return 1; \
    } \
} while (0)

int main(void) {
    mg_config_t *config = mg_config_create();
    mg_stats_t *stats = mg_stats_create();
    assert(config != NULL && stats != NULL);
    assert(mg_config_set_profile(config, MG_PROFILE_BALANCED) == MG_STATUS_OK);
    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n"
        "[diagnostics]\noutput = \"./c-abi-report\"\nmax_report_bytes = 65536\n") == MG_STATUS_OK);
    assert(mg_config_load_toml(config, "[unknown]\nkey = true\n") == MG_STATUS_PARSE_ERROR);
    assert(mg_last_error() == MG_STATUS_PARSE_ERROR);
    assert(mg_initialize(config) == MG_STATUS_OK);

    void *p = mg_malloc(32);
    assert(p != NULL && mg_last_error() == MG_STATUS_OK);
    memset(p, 0x5a, 32);
    void *q = mg_realloc(p, 96);
    assert(q != NULL && mg_last_error() == MG_STATUS_OK);
    unsigned char *bytes = (unsigned char *)q;
    for (size_t i = 0; i < 32; ++i) assert(bytes[i] == 0x5a);
    mg_free(q);
    mg_free(NULL);

    unsigned char *z = (unsigned char *)mg_calloc(8, 4);
    assert(z != NULL);
    for (size_t i = 0; i < 32; ++i) assert(z[i] == 0);
    mg_free(z);
    assert(mg_calloc(SIZE_MAX, 2) == NULL);
    assert(mg_last_error() == MG_STATUS_INVALID_ARGUMENT);
    void *a = mg_aligned_alloc(64, 64);
    assert(a != NULL && ((uintptr_t)a % 64) == 0);
    mg_free(a);
    assert(mg_aligned_alloc(3, 64) == NULL);
    assert(mg_last_error() == MG_STATUS_INVALID_ARGUMENT);

    assert(mg_get_stats(stats) == MG_STATUS_OK);
    assert(mg_stats_live_allocations(stats) == 0);
    assert(mg_stats_live_bytes(stats) == 0);
    assert(mg_validate_heap() == MG_STATUS_OK);
    assert(mg_flush_reports() == MG_STATUS_OK);
    assert(mg_shutdown() == MG_STATUS_OK);

    mg_stats_destroy(stats);
    mg_config_destroy(config);
    return 0;
}
