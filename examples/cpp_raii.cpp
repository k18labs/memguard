#include "memguard/memguard.hpp"

#include <cstring>

int main() {
    memguard::Config config;
    if (!config || config.set_profile(MG_PROFILE_BALANCED) != MG_STATUS_OK) return 1;

    memguard::Runtime runtime(config);
    if (!runtime) return 2;

    try {
        auto buffer = memguard::allocate_bytes(128);
        std::memset(buffer.get(), 0x5a, buffer.size());
    } catch (...) {
        return 3;
    }

    return runtime.close() == MG_STATUS_OK ? 0 : 4;
}
