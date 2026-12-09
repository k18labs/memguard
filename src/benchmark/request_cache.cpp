#include "request_cache.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <memory_resource>
#include <new>
#include <string_view>
#include <vector>

namespace memguard::benchmark {
namespace {

constexpr std::size_t kCacheCapacity = 32;
constexpr std::uint64_t kBootstrapRequests = 16;
using Clock = std::chrono::steady_clock;

class AdapterMemoryResource final : public std::pmr::memory_resource {
public:
    explicit AdapterMemoryResource(const AllocatorAdapter& adapter) noexcept : adapter_(adapter) {}

    [[nodiscard]] std::uint64_t allocations() const noexcept { return allocations_; }
    [[nodiscard]] std::uint64_t outstanding() const noexcept { return outstanding_; }
    [[nodiscard]] bool healthy() const noexcept { return healthy_; }
    [[nodiscard]] bool fully_released() const noexcept {
        return healthy_ && outstanding_ == 0 && allocations_ == deallocations_;
    }

private:
    void* do_allocate(const std::size_t bytes, const std::size_t alignment) override {
        void* const memory = adapter_.allocate(bytes, alignment);
        if (memory == nullptr) throw std::bad_alloc{};
        ++allocations_;
        ++outstanding_;
        return memory;
    }

    void do_deallocate(void* const memory, const std::size_t bytes, const std::size_t alignment) override {
        if (!adapter_.deallocate(memory, bytes, alignment)) {
            healthy_ = false;
            return;
        }
        ++deallocations_;
        if (outstanding_ == 0) healthy_ = false;
        else --outstanding_;
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }

    const AllocatorAdapter& adapter_;
    std::uint64_t allocations_{0};
    std::uint64_t deallocations_{0};
    std::uint64_t outstanding_{0};
    bool healthy_{true};
};

std::uint64_t mix64(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31U);
}

std::uint64_t hash_text(const std::string_view text) noexcept {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char byte : text) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::pmr::string make_key(const std::uint64_t id, std::pmr::memory_resource* const resource) {
    std::array<char, 32> digits{};
    const auto encoded = std::to_chars(digits.data(), digits.data() + digits.size(), id);
    std::pmr::string key(resource);
    key.append(digits.data(), encoded.ptr);
    key.push_back('_');
    const std::size_t suffix_size = 1 + static_cast<std::size_t>(id % 31);
    for (std::size_t index = 0; index < suffix_size; ++index) {
        key.push_back(static_cast<char>('a' + ((id + index * 13) % 26)));
    }
    return key;
}

std::pmr::string make_value(const std::uint64_t seed, const std::uint64_t request,
                            std::pmr::memory_resource* const resource) {
    std::pmr::string value(resource);
    const std::size_t length = 24 + static_cast<std::size_t>(mix64(seed ^ request) % 105);
    value.reserve(length);
    auto state = mix64(seed + request * 0x9e3779b97f4a7c15ULL);
    for (std::size_t index = 0; index < length; ++index) {
        state = mix64(state + index);
        value.push_back(static_cast<char>('A' + state % 26));
    }
    return value;
}

struct CacheEntry {
    std::uint64_t id{0};
    std::pmr::string key;
    std::pmr::string value;

    CacheEntry(const std::uint64_t entry_id, const std::string_view entry_key,
               const std::string_view entry_value, std::pmr::memory_resource* const resource)
        : id(entry_id), key(entry_key, resource), value(entry_value, resource) {}
};

bool execute(const std::uint64_t iterations, const std::uint64_t seed,
             const std::span<std::uint64_t> latency_samples, RequestCacheResult* const result,
             AdapterMemoryResource* const resource) {
    std::pmr::vector<CacheEntry> cache(resource);
    cache.reserve(kCacheCapacity);
    std::size_t eviction_cursor = 0;
    std::uint64_t checksum = 0xcbf29ce484222325ULL;
    std::uint64_t evictions = 0;
    std::uint64_t updates = 0;
    const std::uint64_t stride = latency_samples.empty()
        ? iterations + 1
        : std::max<std::uint64_t>(1, (iterations + latency_samples.size() - 1) / latency_samples.size());
    std::size_t sample_index = 0;

    for (std::uint64_t index = 0; index < iterations; ++index) {
        const bool insert = index < kBootstrapRequests || index % 4 == 0;
        const bool update = !insert && index % 4 == 2;
        std::uint64_t key_id = 0;
        if (insert) {
            key_id = index < kBootstrapRequests ? index : 0x100000000ULL + index;
        } else {
            if (cache.empty()) return false;
            const auto selected = static_cast<std::size_t>(mix64(seed ^ index) % cache.size());
            key_id = cache[selected].id;
        }

        const bool sample = index % stride == 0 && sample_index < latency_samples.size();
        const auto start = sample ? Clock::now() : Clock::time_point{};
        auto key = make_key(key_id, resource);
        auto found = std::find_if(cache.begin(), cache.end(), [&](const CacheEntry& entry) {
            return entry.key == key;
        });
        std::uint64_t value_hash = 0;
        if (insert) {
            if (found != cache.end()) return false;
            auto value = make_value(seed, index, resource);
            value_hash = hash_text(value);
            if (cache.size() < kCacheCapacity) {
                cache.emplace_back(key_id, key, value, resource);
            } else {
                auto& victim = cache[eviction_cursor];
                victim.id = key_id;
                victim.key.assign(key);
                victim.value.assign(value);
                eviction_cursor = (eviction_cursor + 1) % kCacheCapacity;
                ++evictions;
            }
        } else {
            if (found == cache.end()) return false;
            if (update) {
                auto value = make_value(seed, index, resource);
                found->value.assign(value);
                ++updates;
            }
            value_hash = hash_text(found->value);
        }
        const std::uint64_t operation = insert ? 1 : (update ? 3 : 2);
        checksum ^= mix64(key_id ^ value_hash ^ (operation << 56U) ^ index);
        checksum *= 1099511628211ULL;
        if (sample) {
            latency_samples[sample_index++] = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
        }
    }

    result->request_count = iterations;
    result->allocation_count = resource->allocations();
    result->eviction_count = evictions;
    result->update_count = updates;
    result->checksum = checksum;
    result->sample_count = sample_index;
    return resource->healthy();
}

} // namespace

bool run_request_cache(const AllocatorAdapter& adapter, const std::uint64_t iterations,
                       const std::uint64_t seed, const std::span<std::uint64_t> latency_samples,
                       RequestCacheResult* const result) noexcept {
    if (result == nullptr || iterations == 0 || !adapter.allocate || !adapter.deallocate) return false;
    *result = {};
    AdapterMemoryResource resource(adapter);
    try {
        if (!execute(iterations, seed, latency_samples, result, &resource)) return false;
    } catch (...) {
        return false;
    }
    result->outstanding_allocations = resource.outstanding();
    return resource.fully_released() && result->outstanding_allocations == 0;
}

} // namespace memguard::benchmark
