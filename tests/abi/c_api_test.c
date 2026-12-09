#include "memguard/memguard.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <direct.h>
#define remove_directory _rmdir
#elif defined(__linux__)
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define remove_directory rmdir
#else
#include <unistd.h>
#define remove_directory rmdir
#endif

/* Keep API calls inside checks active in optimized builds where NDEBUG is set. */
#undef assert
#define assert(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #expression); \
        return 1; \
    } \
} while (0)

typedef char mg_status_uses_c_int[(sizeof(mg_status_t) == sizeof(int)) ? 1 : -1];
typedef char mg_profile_uses_c_int[(sizeof(mg_profile_t) == sizeof(int)) ? 1 : -1];

int main(void) {
    assert(MG_STATUS_OK == 0 && MG_STATUS_INVALID_ARGUMENT == 1 &&
           MG_STATUS_NOT_INITIALIZED == 2 && MG_STATUS_ALREADY_INITIALIZED == 3 &&
           MG_STATUS_OUT_OF_MEMORY == 4 && MG_STATUS_LIMIT_EXCEEDED == 5 &&
           MG_STATUS_INVALID_POINTER == 6 && MG_STATUS_DOUBLE_FREE == 7 &&
           MG_STATUS_REDZONE_CORRUPTION == 8 && MG_STATUS_METADATA_CORRUPTION == 9 &&
           MG_STATUS_RESOURCE_FAILURE == 10 && MG_STATUS_BUSY == 11 &&
           MG_STATUS_IO_ERROR == 12 && MG_STATUS_PARSE_ERROR == 13);
    assert(MG_PROFILE_PERFORMANCE == 0 && MG_PROFILE_BALANCED == 1 &&
           MG_PROFILE_HARDENED == 2 && MG_PROFILE_DIAGNOSTIC == 3);

    const char *blocker = "memguard-c-abi-output-blocker";
    (void)remove("memguard-c-abi-output-blocker/memguard-report.json");
    (void)remove_directory(blocker);
    (void)remove("memguard-c-abi-sarif/memguard-report.sarif");
    (void)remove_directory("memguard-c-abi-sarif");
    FILE *blocker_file = fopen(blocker, "wb");
    assert(blocker_file != NULL);
    assert(fclose(blocker_file) == 0);

    mg_config_t *config = mg_config_create();
    mg_stats_t *stats = mg_stats_create();
    char oversized_toml[64U * 1024U + 2U];
    assert(config != NULL && stats != NULL);
    memset(oversized_toml, ' ', sizeof(oversized_toml));
    oversized_toml[sizeof(oversized_toml) - 1] = '\0';
    assert(mg_malloc(32) == NULL && mg_last_error() == MG_STATUS_NOT_INITIALIZED);
    assert(mg_calloc(2, 16) == NULL && mg_last_error() == MG_STATUS_NOT_INITIALIZED);
    assert(mg_realloc(NULL, 32) == NULL && mg_last_error() == MG_STATUS_NOT_INITIALIZED);
    assert(mg_aligned_alloc(64, 64) == NULL && mg_last_error() == MG_STATUS_NOT_INITIALIZED);
    assert(mg_config_set_profile(config, MG_PROFILE_BALANCED) == MG_STATUS_OK);
    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n"
        "[diagnostics]\noutput = \"./memguard-c-abi-output-blocker\"\nmax_report_bytes = 65536\n") == MG_STATUS_OK);
    assert(mg_config_load_toml(config, "[unknown]\nkey = true\n") == MG_STATUS_PARSE_ERROR);
    assert(mg_last_error() == MG_STATUS_PARSE_ERROR);
    assert(mg_config_load_toml(config, oversized_toml) == MG_STATUS_LIMIT_EXCEEDED);
    assert(mg_last_error() == MG_STATUS_LIMIT_EXCEEDED);
    assert(mg_initialize(config) == MG_STATUS_OK);

    unsigned char *realloc_from_null = (unsigned char *)mg_realloc(NULL, 40);
    assert(realloc_from_null != NULL && mg_last_error() == MG_STATUS_OK);
    memset(realloc_from_null, 0x31, 40);
    assert(mg_realloc(realloc_from_null, 0) == NULL);
    assert(mg_last_error() == MG_STATUS_OK);
    assert(mg_realloc(NULL, 0) == NULL);
    assert(mg_last_error() == MG_STATUS_INVALID_ARGUMENT);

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
    void *medium = mg_malloc(8192);
    assert(medium != NULL);
    mg_free(medium);

    assert(mg_get_stats(stats) == MG_STATUS_OK);
    assert(mg_stats_live_allocations(stats) == 0);
    assert(mg_stats_live_bytes(stats) == 0);
    assert(mg_stats_small_slab_count(stats) > 0);
    assert(mg_stats_medium_span_leases(stats) > 0);
    void *fragmentation_probe = mg_malloc(8192);
    assert(fragmentation_probe != NULL);
    assert(mg_get_stats(stats) == MG_STATUS_OK);
    const uint64_t span_free = mg_stats_span_free_bytes(stats);
    const uint64_t span_largest = mg_stats_span_largest_free_range_bytes(stats);
    const uint64_t span_fragmented = mg_stats_span_fragmented_free_bytes(stats);
    const uint64_t reserved_virtual = mg_stats_reserved_virtual_bytes(stats);
    const uint64_t reserved_estimate = mg_stats_reserved_overhead_and_free_estimate_bytes(stats);
    assert(span_largest <= span_free);
    assert(span_fragmented == span_free - span_largest);
    assert(reserved_virtual >= 64 * 1024 + 1024 * 1024);
    assert(reserved_estimate <= reserved_virtual);
    mg_free(fragmentation_probe);
    assert(mg_validate_heap() == MG_STATUS_OK);
    assert(mg_flush_reports() == MG_STATUS_IO_ERROR);
    assert(mg_get_stats(stats) == MG_STATUS_OK);
    assert(mg_stats_dropped_events(stats) > 0);

    assert(remove(blocker) == 0);
    assert(mg_flush_reports() == MG_STATUS_OK);
    FILE *report = fopen("memguard-c-abi-output-blocker/memguard-report.json", "rb");
    assert(report != NULL);
    char report_contents[65536];
    const size_t report_size = fread(report_contents, 1, sizeof(report_contents) - 1, report);
    assert(fclose(report) == 0);
    report_contents[report_size] = '\0';
    assert(strstr(report_contents, "\"event\":\"EVENT_LOSS\"") != NULL);
    assert(strstr(report_contents, "\"allocator_statistics\"") != NULL);
    assert(strstr(report_contents, "\"span_fragmented_free_bytes\"") != NULL);
    assert(strstr(report_contents, "\"reserved_virtual_bytes\"") != NULL);
    assert(strstr(report_contents, "\"reserved_overhead_and_free_estimate_bytes\"") != NULL);

    /* A failed replacement must leave the last complete report readable. */
#ifdef _WIN32
    HANDLE held_report = CreateFileA(
        "memguard-c-abi-output-blocker\\memguard-report.json", GENERIC_READ,
        FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(held_report != INVALID_HANDLE_VALUE);
    assert(mg_flush_reports() == MG_STATUS_IO_ERROR);
    assert(CloseHandle(held_report));
#elif defined(__linux__)
    if (geteuid() != 0) {
        assert(chmod("memguard-c-abi-output-blocker", S_IRUSR | S_IXUSR) == 0);
        assert(mg_flush_reports() == MG_STATUS_IO_ERROR);
        assert(chmod("memguard-c-abi-output-blocker", S_IRUSR | S_IWUSR | S_IXUSR) == 0);
    }
#endif
    report = fopen("memguard-c-abi-output-blocker/memguard-report.json", "rb");
    assert(report != NULL);
    char preserved_contents[65536];
    const size_t preserved_size = fread(preserved_contents, 1, sizeof(preserved_contents), report);
    assert(fclose(report) == 0);
    assert(preserved_size == report_size);
    assert(memcmp(preserved_contents, report_contents, report_size) == 0);
#ifdef _WIN32
    WIN32_FIND_DATAA temporary_entry;
    HANDLE temporary_search = FindFirstFileA(
        "memguard-c-abi-output-blocker\\memguard-report.json.tmp.*", &temporary_entry);
    assert(temporary_search == INVALID_HANDLE_VALUE);
#elif defined(__linux__)
    DIR *report_directory = opendir("memguard-c-abi-output-blocker");
    assert(report_directory != NULL);
    int found_temporary = 0;
    struct dirent *entry;
    while ((entry = readdir(report_directory)) != NULL) {
        if (strstr(entry->d_name, "memguard-report.json.tmp.") == entry->d_name) {
            found_temporary = 1;
        }
    }
    assert(closedir(report_directory) == 0);
    assert(found_temporary == 0);
#endif

    unsigned char *live_at_shutdown = (unsigned char *)mg_malloc(24);
    assert(live_at_shutdown != NULL);
    memset(live_at_shutdown, 0xa7, 24);
    assert(mg_shutdown() == MG_STATUS_BUSY);
    assert(mg_last_error() == MG_STATUS_BUSY);
    for (size_t i = 0; i < 24; ++i) assert(live_at_shutdown[i] == 0xa7);
    mg_free(live_at_shutdown);
    assert(mg_shutdown() == MG_STATUS_OK);

    assert(remove("memguard-c-abi-output-blocker/memguard-report.json") == 0);
    assert(remove_directory("memguard-c-abi-output-blocker") == 0);

#if defined(__linux__)
    /* Exercise cleanup when the temporary file was written but rename fails. */
    const char *rename_output = "memguard-c-abi-rename-failure";
    const char *rename_target = "memguard-c-abi-rename-failure/memguard-report.json";
    const char *rename_sentinel = "memguard-c-abi-rename-failure/memguard-report.json/keep";
    assert(mkdir(rename_output, S_IRUSR | S_IWUSR | S_IXUSR) == 0);
    assert(mkdir(rename_target, S_IRUSR | S_IWUSR | S_IXUSR) == 0);
    FILE *sentinel = fopen(rename_sentinel, "wb");
    assert(sentinel != NULL);
    assert(fwrite("old", 1, 3, sentinel) == 3);
    assert(fclose(sentinel) == 0);
    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n"
        "[diagnostics]\noutput = \"./memguard-c-abi-rename-failure\"\n") == MG_STATUS_OK);
    assert(mg_initialize(config) == MG_STATUS_OK);
    assert(mg_flush_reports() == MG_STATUS_IO_ERROR);
    assert(mg_shutdown() == MG_STATUS_OK);
    sentinel = fopen(rename_sentinel, "rb");
    assert(sentinel != NULL);
    char sentinel_contents[4] = {0};
    assert(fread(sentinel_contents, 1, sizeof(sentinel_contents), sentinel) == 3);
    assert(fclose(sentinel) == 0);
    assert(memcmp(sentinel_contents, "old", 3) == 0);
    DIR *rename_directory = opendir(rename_output);
    assert(rename_directory != NULL);
    int rename_temporary_found = 0;
    while ((entry = readdir(rename_directory)) != NULL) {
        if (strstr(entry->d_name, "memguard-report.json.tmp.") == entry->d_name) {
            rename_temporary_found = 1;
        }
    }
    assert(closedir(rename_directory) == 0);
    assert(rename_temporary_found == 0);
    assert(remove(rename_sentinel) == 0);
    assert(remove_directory(rename_target) == 0);
    assert(remove_directory(rename_output) == 0);
#endif

    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n"
        "[diagnostics]\nformat = \"sarif\"\noutput = \"./memguard-c-abi-sarif\"\n") == MG_STATUS_OK);
    assert(mg_initialize(config) == MG_STATUS_OK);
    assert(mg_flush_reports() == MG_STATUS_OK);
    report = fopen("memguard-c-abi-sarif/memguard-report.sarif", "rb");
    assert(report != NULL);
    const size_t sarif_size = fread(report_contents, 1, sizeof(report_contents) - 1, report);
    assert(fclose(report) == 0);
    report_contents[sarif_size] = '\0';
    assert(strstr(report_contents, "\"version\":\"2.1.0\"") != NULL);
    assert(strstr(report_contents, "\"allocator_statistics\"") != NULL);
    assert(mg_shutdown() == MG_STATUS_OK);
    assert(remove("memguard-c-abi-sarif/memguard-report.sarif") == 0);
    assert(remove_directory("memguard-c-abi-sarif") == 0);

    assert(mg_config_set_profile(config, MG_PROFILE_HARDENED) == MG_STATUS_OK);
    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"performance\"\n") == MG_STATUS_OK);
    assert(mg_initialize(config) == MG_STATUS_OK);
    void *small_allocation = mg_malloc(16);
    assert(small_allocation != NULL);
    assert(mg_get_stats(stats) == MG_STATUS_OK);
    assert(mg_stats_guarded_allocations(stats) == 0);
    assert(mg_stats_small_slab_count(stats) == 1);
    mg_free(small_allocation);
    assert(mg_shutdown() == MG_STATUS_OK);

    assert(mg_config_load_toml(config,
        "schema_version = 1\n[runtime]\nprofile = \"performance\"\n") == MG_STATUS_OK);
    assert(mg_config_set_profile(config, MG_PROFILE_HARDENED) == MG_STATUS_OK);
    assert(mg_initialize(config) == MG_STATUS_OK);
    small_allocation = mg_malloc(16);
    assert(small_allocation != NULL);
    assert(mg_get_stats(stats) == MG_STATUS_OK);
    assert(mg_stats_guarded_allocations(stats) == 1);
    assert(mg_stats_small_slab_count(stats) == 0);
    mg_free(small_allocation);
    assert(mg_shutdown() == MG_STATUS_OK);

    mg_stats_destroy(stats);
    mg_config_destroy(config);
    return 0;
}
