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
    MG_STATUS_OK = 0,
    MG_STATUS_INVALID_ARGUMENT = 1,
    MG_STATUS_NOT_INITIALIZED = 2,
    MG_STATUS_ALREADY_INITIALIZED = 3,
    MG_STATUS_OUT_OF_MEMORY = 4,
    MG_STATUS_LIMIT_EXCEEDED = 5,
    MG_STATUS_INVALID_POINTER = 6,
    MG_STATUS_DOUBLE_FREE = 7,
    MG_STATUS_REDZONE_CORRUPTION = 8,
    MG_STATUS_METADATA_CORRUPTION = 9,
    MG_STATUS_RESOURCE_FAILURE = 10,
    MG_STATUS_BUSY = 11,
    MG_STATUS_IO_ERROR = 12,
    MG_STATUS_PARSE_ERROR = 13
};

typedef int32_t mg_profile_t;
enum {
    MG_PROFILE_PERFORMANCE = 0,
    MG_PROFILE_BALANCED = 1,
    MG_PROFILE_HARDENED = 2,
    MG_PROFILE_DIAGNOSTIC = 3
};

MG_API mg_config_t * MG_CALL mg_config_create(void);
MG_API void  MG_CALL mg_config_destroy(mg_config_t *config);
MG_API mg_status_t  MG_CALL mg_config_set_profile(mg_config_t *config, mg_profile_t profile);
/* TOML input is limited to 64 KiB; larger strings return MG_STATUS_LIMIT_EXCEEDED. */
MG_API mg_status_t  MG_CALL mg_config_load_toml(mg_config_t *config, const char *toml);
MG_API mg_stats_t * MG_CALL mg_stats_create(void);
MG_API void  MG_CALL mg_stats_destroy(mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_live_allocations(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_live_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_peak_live_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_failed_allocations(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_quarantined_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_guarded_allocations(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_dropped_events(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_small_slab_count(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_medium_span_leases(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_span_free_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_span_largest_free_range_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_span_fragmented_free_bytes(const mg_stats_t *stats);
MG_API uint64_t  MG_CALL mg_stats_reserved_virtual_bytes(const mg_stats_t *stats);
MG_API uint64_t MG_CALL mg_stats_reserved_overhead_and_free_estimate_bytes(const mg_stats_t *stats);

/* With NULL, loads MEMGUARD_CONFIG or MEMGUARD_PROFILE when set; the variables are exclusive. */
MG_API mg_status_t  MG_CALL mg_initialize(const mg_config_t *config);
/* Returns MG_STATUS_BUSY while allocations remain live or a report flush is active. */
MG_API mg_status_t  MG_CALL mg_shutdown(void);
MG_API void * MG_CALL mg_malloc(size_t size);
MG_API void * MG_CALL mg_calloc(size_t count, size_t size);
MG_API void * MG_CALL mg_realloc(void *ptr, size_t size);
MG_API void  MG_CALL mg_free(void *ptr);
MG_API void * MG_CALL mg_aligned_alloc(size_t alignment, size_t size);
MG_API mg_status_t  MG_CALL mg_last_error(void);
MG_API mg_status_t  MG_CALL mg_get_stats(mg_stats_t *stats);
MG_API mg_status_t  MG_CALL mg_validate_heap(void);
/* Returns MG_STATUS_BUSY while another report flush is active. */
MG_API mg_status_t  MG_CALL mg_flush_reports(void);

#ifdef __cplusplus
}
#endif
#endif
