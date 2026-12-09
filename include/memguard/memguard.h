#ifndef MEMGUARD_MEMGUARD_H
#define MEMGUARD_MEMGUARD_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(MEMGUARD_USE_SHARED)
# if defined(MEMGUARD_BUILDING_SHARED)
#  define MG_API __declspec(dllexport)
# else
#  define MG_API __declspec(dllimport)
# endif
#elif defined(__GNUC__) && defined(MEMGUARD_USE_SHARED)
# define MG_API __attribute__((visibility("default")))
#else
# define MG_API
#endif

/* Keep the public ABI cdecl even when a Windows consumer uses /Gz or /Gr. */
#if defined(_WIN32)
# define MG_CALL __cdecl
#else
# define MG_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mg_config mg_config_t;
typedef struct mg_stats mg_stats_t;

typedef int32_t mg_status_t;
enum {
    MG_STATUS_OK = 0, MG_STATUS_INVALID_ARGUMENT, MG_STATUS_NOT_INITIALIZED,
    MG_STATUS_ALREADY_INITIALIZED, MG_STATUS_OUT_OF_MEMORY, MG_STATUS_LIMIT_EXCEEDED,
    MG_STATUS_INVALID_POINTER, MG_STATUS_DOUBLE_FREE, MG_STATUS_REDZONE_CORRUPTION,
    MG_STATUS_METADATA_CORRUPTION, MG_STATUS_RESOURCE_FAILURE, MG_STATUS_BUSY,
    MG_STATUS_IO_ERROR, MG_STATUS_PARSE_ERROR
};

typedef int32_t mg_profile_t;
enum {
    MG_PROFILE_PERFORMANCE = 0, MG_PROFILE_BALANCED, MG_PROFILE_HARDENED, MG_PROFILE_DIAGNOSTIC
};

MG_API MG_CALL mg_config_t *mg_config_create(void);
MG_API MG_CALL void mg_config_destroy(mg_config_t *config);
MG_API MG_CALL mg_status_t mg_config_set_profile(mg_config_t *config, mg_profile_t profile);
MG_API MG_CALL mg_status_t mg_config_load_toml(mg_config_t *config, const char *toml);
MG_API MG_CALL mg_stats_t *mg_stats_create(void);
MG_API MG_CALL void mg_stats_destroy(mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_live_allocations(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_live_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_peak_live_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_failed_allocations(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_quarantined_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_guarded_allocations(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_dropped_events(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_small_slab_count(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_medium_span_leases(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_span_free_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_span_largest_free_range_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_span_fragmented_free_bytes(const mg_stats_t *stats);
MG_API MG_CALL uint64_t mg_stats_reserved_virtual_bytes(const mg_stats_t *stats);

/* With NULL, loads MEMGUARD_CONFIG or MEMGUARD_PROFILE when set; the variables are exclusive. */
MG_API MG_CALL mg_status_t mg_initialize(const mg_config_t *config);
MG_API MG_CALL mg_status_t mg_shutdown(void);
MG_API MG_CALL void *mg_malloc(size_t size);
MG_API MG_CALL void *mg_calloc(size_t count, size_t size);
MG_API MG_CALL void *mg_realloc(void *ptr, size_t size);
MG_API MG_CALL void mg_free(void *ptr);
MG_API MG_CALL void *mg_aligned_alloc(size_t alignment, size_t size);
MG_API MG_CALL mg_status_t mg_last_error(void);
MG_API MG_CALL mg_status_t mg_get_stats(mg_stats_t *stats);
MG_API MG_CALL mg_status_t mg_validate_heap(void);
MG_API MG_CALL mg_status_t mg_flush_reports(void);

#ifdef __cplusplus
}
#endif
#endif
