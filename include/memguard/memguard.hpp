#pragma once

#include "memguard/memguard.h"

#include <cstddef>
#include <limits>
#include <new>
#include <utility>

namespace memguard {

class Config {
public:
    Config() noexcept : handle_(mg_config_create()) {}
    ~Config() { mg_config_destroy(handle_); }

    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    Config(Config&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
    Config& operator=(Config&& other) noexcept {
        if (this != &other) {
            mg_config_destroy(handle_);
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] explicit operator bool() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] mg_status_t set_profile(mg_profile_t profile) noexcept {
        return mg_config_set_profile(handle_, profile);
    }
    [[nodiscard]] mg_status_t load_toml(const char* toml) noexcept {
        return mg_config_load_toml(handle_, toml);
    }
    [[nodiscard]] const mg_config_t* native_handle() const noexcept { return handle_; }

private:
    mg_config_t* handle_{nullptr};
};

class Runtime {
public:
    explicit Runtime(const Config& config) noexcept
        : status_(config ? mg_initialize(config.native_handle()) : MG_STATUS_INVALID_ARGUMENT),
          active_(status_ == MG_STATUS_OK) {}
    // Best-effort shutdown. Call close() explicitly to observe BUSY or other shutdown errors;
    // on failure mg_last_error() retains the native status and mg_shutdown() may be retried.
    ~Runtime() { static_cast<void>(close()); }

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Runtime(Runtime&&) = delete;
    Runtime& operator=(Runtime&&) = delete;

    [[nodiscard]] mg_status_t status() const noexcept { return status_; }
    [[nodiscard]] explicit operator bool() const noexcept { return active_; }
    [[nodiscard]] mg_status_t close() noexcept {
        if (!active_) return status_;
        status_ = mg_shutdown();
        if (status_ == MG_STATUS_OK) active_ = false;
        return status_;
    }

private:
    mg_status_t status_{MG_STATUS_NOT_INITIALIZED};
    bool active_{false};
};

class UniqueAllocation {
public:
    UniqueAllocation() noexcept = default;
    UniqueAllocation(void* pointer, std::size_t size) noexcept : pointer_(pointer), size_(size) {}
    ~UniqueAllocation() { reset(); }

    UniqueAllocation(const UniqueAllocation&) = delete;
    UniqueAllocation& operator=(const UniqueAllocation&) = delete;
    UniqueAllocation(UniqueAllocation&& other) noexcept
        : pointer_(std::exchange(other.pointer_, nullptr)), size_(std::exchange(other.size_, 0)) {}
    UniqueAllocation& operator=(UniqueAllocation&& other) noexcept {
        if (this != &other) {
            reset();
            pointer_ = std::exchange(other.pointer_, nullptr);
            size_ = std::exchange(other.size_, 0);
        }
        return *this;
    }

    [[nodiscard]] void* get() const noexcept { return pointer_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] explicit operator bool() const noexcept { return pointer_ != nullptr; }
    [[nodiscard]] void* release() noexcept {
        size_ = 0;
        return std::exchange(pointer_, nullptr);
    }
    void reset(void* replacement = nullptr, std::size_t size = 0) noexcept {
        if (pointer_ != nullptr) mg_free(pointer_);
        pointer_ = replacement;
        size_ = replacement == nullptr ? 0 : size;
    }

private:
    void* pointer_{nullptr};
    std::size_t size_{0};
};

[[nodiscard]] inline UniqueAllocation allocate_bytes(std::size_t size) {
    void* const pointer = mg_malloc(size);
    if (pointer == nullptr) throw std::bad_alloc();
    return UniqueAllocation(pointer, size);
}

[[nodiscard]] inline UniqueAllocation allocate_zeroed_bytes(std::size_t size) {
    void* const pointer = mg_calloc(1, size);
    if (pointer == nullptr) throw std::bad_alloc();
    return UniqueAllocation(pointer, size);
}

template <class T>
class Allocator {
public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;

    Allocator() noexcept = default;
    template <class U> Allocator(const Allocator<U>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t count) {
        if (count > max_size()) throw std::bad_array_new_length();
        // A standard allocator may be asked for zero elements. Give it a
        // suitably aligned, freeable one-element block rather than forwarding
        // a zero-byte request to the C API, which rejects it.
        const std::size_t bytes = (count == 0 ? 1 : count) * sizeof(T);
        void* pointer = nullptr;
        if (alignof(T) <= alignof(std::max_align_t)) {
            pointer = mg_malloc(bytes);
        } else {
            const std::size_t remainder = bytes % alignof(T);
            std::size_t rounded = bytes;
            if (remainder != 0) {
                const std::size_t extra = alignof(T) - remainder;
                if (rounded > std::numeric_limits<std::size_t>::max() - extra)
                    throw std::bad_array_new_length();
                rounded += extra;
            }
            pointer = mg_aligned_alloc(alignof(T), rounded);
        }
        if (pointer == nullptr) throw std::bad_alloc();
        return static_cast<T*>(pointer);
    }

    void deallocate(T* pointer, std::size_t) noexcept { mg_free(pointer); }
    [[nodiscard]] constexpr std::size_t max_size() const noexcept {
        return std::numeric_limits<std::size_t>::max() / sizeof(T);
    }

    template <class U> friend constexpr bool operator==(Allocator, Allocator<U>) noexcept {
        return true;
    }
};

} // namespace memguard
