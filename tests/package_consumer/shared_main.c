#include <memguard/memguard.h>

int main(void) {
    mg_config_t *config = mg_config_create();
    if (config == 0) return 1;
    if (mg_config_set_profile(config, MG_PROFILE_BALANCED) != MG_STATUS_OK) {
        mg_config_destroy(config);
        return 2;
    }
    if (mg_initialize(config) != MG_STATUS_OK) {
        mg_config_destroy(config);
        return 3;
    }
    void *allocation = mg_malloc(32);
    if (allocation == 0) {
        mg_shutdown();
        mg_config_destroy(config);
        return 4;
    }
    mg_free(allocation);
    const mg_status_t shutdown_status = mg_shutdown();
    mg_config_destroy(config);
    return shutdown_status == MG_STATUS_OK ? 0 : 5;
}
