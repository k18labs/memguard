#define _GNU_SOURCE
#include <stdlib.h>

__attribute__((constructor)) static void mark_loaded(void) {
    (void)setenv("MEMGUARD_BENCH_PRELOAD_FIXTURE", "loaded", 1);
}
