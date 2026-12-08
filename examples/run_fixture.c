#include "memguard/memguard.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (mg_initialize(NULL) != MG_STATUS_OK) return 20;
    if (argc > 1 && strcmp(argv[1], "--expect-access-fault") == 0) {
        volatile unsigned char *const invalid_address = (volatile unsigned char *)(uintptr_t)1;
        *invalid_address = 1;
        return 31;
    }
    if (argc > 1 && strcmp(argv[1], "--expect-access-fault-after-shutdown") == 0) {
        if (mg_shutdown() != MG_STATUS_OK) return 32;
        volatile unsigned char *const invalid_address = (volatile unsigned char *)(uintptr_t)1;
        *invalid_address = 1;
        return 33;
    }
    void *allocation = mg_malloc(128);
    if (allocation == NULL) {
        (void)mg_shutdown();
        return 21;
    }

    mg_stats_t *stats = mg_stats_create();
    if (stats == NULL || mg_get_stats(stats) != MG_STATUS_OK) {
        mg_stats_destroy(stats);
        mg_free(allocation);
        (void)mg_shutdown();
        return 22;
    }
    int result = 0;
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--expect-pooled") == 0) {
            if (mg_stats_small_slab_count(stats) == 0 || mg_stats_guarded_allocations(stats) != 0)
                result = 23;
        } else if (strcmp(argv[index], "--expect-guarded") == 0) {
            if (mg_stats_guarded_allocations(stats) != 1) result = 24;
        } else if (strcmp(argv[index], "--expect-fatal-redzone") == 0) {
            ((unsigned char *)allocation)[128] = 0;
            mg_free(allocation);
            result = 29;
        } else if (strcmp(argv[index], "--expect-fatal-realloc") == 0) {
            ((unsigned char *)allocation)[128] = 0;
            (void)mg_realloc(allocation, 256);
            result = 30;
        } else if (strcmp(argv[index], "--expect-value") == 0 && index + 1 < argc) {
            if (strcmp(argv[++index], "argument with spaces") != 0) result = 28;
        } else if (strcmp(argv[index], "--exit") == 0 && index + 1 < argc) {
            const long requested = strtol(argv[++index], NULL, 10);
            if (requested < 0 || requested > 255) result = 25;
            else result = (int)requested;
        } else {
            result = 26;
        }
    }

    mg_stats_destroy(stats);
    mg_free(allocation);
    if (mg_shutdown() != MG_STATUS_OK) return 27;
    return result;
}
