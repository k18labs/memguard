#include "route_index.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <memory_resource>
#include <new>
#include <string_view>
#include <unordered_map>

namespace memguard::benchmark {
namespace {

using Clock = std::chrono::steady_clock;

std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31U);
}

std::uint64_t hash(std::string_view text) noexcept {
    std::uint64_t value = 14695981039346656037ULL;
    for (const unsigned char byte : text) {
        value ^= byte;
        value *= 1099511628211ULL;
    }
    return value;
}

std::pmr::string route_key(const std::uint64_t id, std::pmr::memory_resource* resource) {
    std::array<char, 24> digits{};
    const auto encoded = std::to_chars(digits.data(), digits.data() + digits.size(), id);
    std::pmr::string key(resource);
    key.append("/api/v", 6);
    key.push_back(static_cast<char>('1' + id % 3));
    key.append("/resource/", 10);
    key.append(digits.data(), encoded.ptr);
    return key;
}

std::pmr::string route_config(std::uint64_t seed, std::uint64_t id,
                              std::pmr::memory_resource* resource) {
    std::pmr::string value(resource);
    const std::size_t length = 72 + static_cast<std::size_t>(mix(seed ^ id) % 185);
    value.reserve(length);
    auto state = mix(seed + id * 0x9e3779b97f4a7c15ULL);
    for (std::size_t index = 0; index < length; ++index) {
        state = mix(state + index);
        value.push_back(static_cast<char>('a' + state % 26));
    }
    return value;
}

class CountingResource final : public std::pmr::memory_resource {
public:
    explicit CountingResource(const AllocatorAdapter& adapter) noexcept : adapter_(adapter) {}
    [[nodiscard]] std::uint64_t allocations() const noexcept { return allocations_; }
    [[nodiscard]] std::uint64_t outstanding() const noexcept { return outstanding_; }
    [[nodiscard]] bool healthy() const noexcept { return healthy_; }
    [[nodiscard]] bool released() const noexcept {
        return healthy_ && outstanding_ == 0 && allocations_ == deallocations_;
    }
private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        void* const memory = adapter_.allocate(bytes, alignment);
        if (memory == nullptr) throw std::bad_alloc{};
        ++allocations_;
        ++outstanding_;
        return memory;
    }
    void do_deallocate(void* memory, std::size_t bytes, std::size_t alignment) override {
        if (!adapter_.deallocate(memory, bytes, alignment)) { healthy_ = false; return; }
        ++deallocations_;
        if (outstanding_ == 0) healthy_ = false;
        else --outstanding_;
    }
    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }
    const AllocatorAdapter& adapter_;
    std::uint64_t allocations_{0}, deallocations_{0}, outstanding_{0};
    bool healthy_{true};
};

bool execute(const std::uint64_t iterations, const std::uint64_t seed,
             const std::span<std::uint64_t> samples, RequestCacheResult* result,
             CountingResource* resource) {
    using Index = std::pmr::unordered_map<std::pmr::string, std::pmr::string>;
    Index routes(resource);
    routes.reserve(kRouteIndexEntries);

    // The index build is intentionally inside the timed operation, matching a
    // service start/reload followed by its request path.
    for (std::uint64_t id = 0; id < kRouteIndexEntries; ++id) {
        routes.emplace(route_key(id, resource), route_config(seed, id, resource));
    }

    const std::uint64_t stride = samples.empty() ? iterations + 1 :
        std::max<std::uint64_t>(1, (iterations + samples.size() - 1) / samples.size());
    std::size_t sample_index = 0;
    std::uint64_t checksum = 0xcbf29ce484222325ULL;
    std::uint64_t updates = 0;
    for (std::uint64_t request = 0; request < iterations; ++request) {
        const auto id = mix(seed ^ request) % kRouteIndexEntries;
        const bool update = request % 5 == 0;
        const bool sample = request % stride == 0 && sample_index < samples.size();
        const auto start = sample ? Clock::now() : Clock::time_point{};
        auto key = route_key(id, resource);
        const auto found = routes.find(key);
        if (found == routes.end()) return false;
        if (update) {
            auto replacement = route_config(seed ^ 0x6a09e667f3bcc909ULL, request, resource);
            found->second.assign(replacement);
            ++updates;
        }
        checksum ^= mix(id ^ hash(found->second) ^ (static_cast<std::uint64_t>(update) << 56U) ^ request);
        checksum *= 1099511628211ULL;
        if (sample) {
            samples[sample_index++] = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
        }
    }
    result->request_count = iterations;
    result->allocation_count = resource->allocations();
    result->update_count = updates;
    result->checksum = checksum;
    result->sample_count = sample_index;
    return resource->healthy();
}

} // namespace

bool run_route_index(const AllocatorAdapter& adapter, const std::uint64_t iterations,
                     const std::uint64_t seed, const std::span<std::uint64_t> latency_samples,
                     RequestCacheResult* const result) noexcept {
    if (result == nullptr || iterations == 0 || !adapter.allocate || !adapter.deallocate) return false;
    *result = {};
    CountingResource resource(adapter);
    try {
        if (!execute(iterations, seed, latency_samples, result, &resource)) return false;
    } catch (...) {
        return false;
    }
    result->outstanding_allocations = resource.outstanding();
    return resource.released() && result->outstanding_allocations == 0;
}

} // namespace memguard::benchmark
