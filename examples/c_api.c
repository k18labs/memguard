#include "memguard/memguard.h"

#include <stddef.h>
#include <string.h>

int main(void) {
    mg_config_t *config = mg_config_create();
    if (config == NULL) return 1;

    if (mg_config_set_profile(config, MG_PROFILE_BALANCED) != MG_STATUS_OK ||
        mg_initialize(config) != MG_STATUS_OK) {
        mg_config_destroy(config);
        return 2;
    }

    unsigned char *buffer = (unsigned char *)mg_malloc(128);
    if (buffer == NULL) {
        (void)mg_shutdown();
        mg_config_destroy(config);
        return 3;
    }
    memset(buffer, 0x5a, 128);
    mg_free(buffer);

    const mg_status_t shutdown_status = mg_shutdown();
    mg_config_destroy(config);
    return shutdown_status == MG_STATUS_OK ? 0 : 4;
}
