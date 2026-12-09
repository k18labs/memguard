#include "memguard/memguard.h"

int main(void) {
    mg_stats_t *stats = mg_stats_create();
    if (stats == 0) return 1;
    const int result = mg_stats_live_allocations(stats) == 0 ? 0 : 2;
    mg_stats_destroy(stats);
    return result;
}
