#include "memguard/memguard.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static LONG WINAPI host_access_fault_handler(PEXCEPTION_POINTERS exception) {
    (void)exception;
    ExitProcess(42);
}
#else
#include <signal.h>
#include <unistd.h>

static void host_access_fault_handler(int signal_number) {
    (void)signal_number;
    _exit(42);
}
#endif

static size_t system_page_size(void) {
#if defined(_WIN32)
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return (size_t)info.dwPageSize;
#else
    const long page_size = sysconf(_SC_PAGESIZE);
    return page_size > 0 ? (size_t)page_size : 0;
#endif
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--expect-host-access-handler") == 0) {
#if defined(_WIN32)
        SetUnhandledExceptionFilter(host_access_fault_handler);
#else
        struct sigaction action = {0};
        action.sa_handler = host_access_fault_handler;
        sigemptyset(&action.sa_mask);
        if (sigaction(SIGSEGV, &action, NULL) != 0) return 34;
#endif
        if (mg_initialize(NULL) != MG_STATUS_OK) return 35;
        volatile unsigned char *const invalid_address = (volatile unsigned char *)(uintptr_t)1;
        *invalid_address = 1;
        return 36;
    }
    if (mg_initialize(NULL) != MG_STATUS_OK) return 20;
    if (argc > 1 && strcmp(argv[1], "--expect-fatal-invalid-free") == 0) {
        mg_free((void *)(uintptr_t)1);
        return 42;
    }
    if (argc > 1 && strcmp(argv[1], "--expect-fatal-double-free") == 0) {
        void *const allocation = mg_malloc(32);
        if (allocation == NULL) return 43;
        mg_free(allocation);
        mg_free(allocation);
        return 44;
    }
    if (argc > 1 && strcmp(argv[1], "--expect-fatal-double-free-realloc") == 0) {
        void *const allocation = mg_malloc(32);
        if (allocation == NULL) return 45;
        mg_free(allocation);
        (void)mg_realloc(allocation, 64);
        return 46;
    }
    if (argc > 1 && strcmp(argv[1], "--expect-guard-page-fault") == 0) {
        void *allocation = mg_malloc(128);
        const size_t page_size = system_page_size();
        if (allocation == NULL || page_size == 0) return 37;
        const uintptr_t accessible_page = (uintptr_t)allocation & ~((uintptr_t)page_size - 1);
        volatile unsigned char *const guard_address =
            (volatile unsigned char *)(accessible_page - 1);
        *guard_address = 1;
        return 38;
    }
    if (argc > 1 && strcmp(argv[1], "--expect-quarantine-fault") == 0) {
        void *warmup = mg_malloc(128);
        if (warmup == NULL) return 39;
        mg_free(warmup);
        void *allocation = mg_malloc(1024 * 1024);
        if (allocation == NULL) return 40;
        mg_free(allocation);
        *((volatile unsigned char *)allocation) = 1;
        return 41;
    }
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
