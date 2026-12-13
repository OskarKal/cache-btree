#include "cache_btree/simd_search.hpp"

#include <stdexcept>
#include <string>

namespace cache_btree {
namespace {



std::size_t scalar_lower_bound(const std::int32_t* keys, std::size_t cnt,
                               std::int32_t key) {
    std::size_t first = 0;
    while (first < cnt) {
        const std::size_t middle = first + (cnt - first) / 2;
        if (keys[middle] < key) {
            first = middle + 1;
        } else {
            cnt = middle;
        }
    }
    return first;
}

std::size_t scalar_upper_bound(const std::int32_t* keys, std::size_t cnt,
                               std::int32_t key) {
    std::size_t first = 0;
    while (first < cnt) {
        const std::size_t middle = first + (cnt - first) / 2;
        if (key < keys[middle]) {
            cnt = middle;
        } else {
            first = middle + 1;
        }
    }
    return first;
}

// room must cover the keys. It may exceed cnt, in which case a SIMD backend can
// read whole vectors past the final key as long as the extra lanes are masked.
std::size_t effective_room(std::size_t cnt, std::size_t room) {
    return room < cnt ? cnt : room;
}

#if CACHE_BTREE_SIMD_USE_SSE2

bool cpu_supports_sse2() {
    __builtin_cpu_init();
#if defined(__x86_64__)
    // The x86-64 ABI requires OS support for SSE2 register state.
    return __builtin_cpu_supports("sse2");
#else
    // On 32-bit x86, conservatively require OS-enabled AVX state as proof
    // that XMM state is saved as well; this may skip SSE2 on older systems.
    return __builtin_cpu_supports("sse2") && __builtin_cpu_supports("avx");
#endif
}

#endif  // CACHE_BTREE_SIMD_USE_SSE2

#if CACHE_BTREE_SIMD_USE_AVX2

bool cpu_os_support_avx2() {
    __builtin_cpu_init();
    // GCC/Clang CPU feature detection includes OSXSAVE/XCR0 checks for AVX.
    return __builtin_cpu_supports("avx2");
}

#endif  // CACHE_BTREE_SIMD_USE_AVX2

bool supported(Backend backend) {
    switch (backend) {
        case Backend::Auto:
        case Backend::Scalar:
            return true;
        case Backend::SSE2:
#if CACHE_BTREE_SIMD_USE_SSE2
            {
                static const bool available = cpu_supports_sse2();
                return available;
            }
#else
            return false;
#endif
        case Backend::AVX2:
#if CACHE_BTREE_SIMD_USE_AVX2
            {
                static const bool available = cpu_os_support_avx2();
                return available;
            }
#else
            return false;
#endif
    }
    return false;
}

[[noreturn]] void unsupported(Backend backend) {
    throw std::invalid_argument("cache_btree: requested search backend is unavailable: " +
                                std::string(backend_name(backend)));
}

std::size_t dispatch_lower(const std::int32_t* keys, std::size_t cnt,
                           std::int32_t key, Backend backend, std::size_t room) {
    switch (backend) {
        case Backend::Scalar:
            return scalar_lower_bound(keys, cnt, key);
#if CACHE_BTREE_SIMD_USE_SSE2
        case Backend::SSE2:
            return detail::sse2_lower_bound(keys, cnt, key, room);
#endif
#if CACHE_BTREE_SIMD_USE_AVX2
        case Backend::AVX2:
            return detail::avx2_lower_bound(keys, cnt, key, room);
#endif
        default:
            unsupported(backend);
    }
}

std::size_t dispatch_upper(const std::int32_t* keys, std::size_t cnt,
                           std::int32_t key, Backend backend, std::size_t room) {
    switch (backend) {
        case Backend::Scalar:
            return scalar_upper_bound(keys, cnt, key);
#if CACHE_BTREE_SIMD_USE_SSE2
        case Backend::SSE2:
            return detail::sse2_upper_bound(keys, cnt, key, room);
#endif
#if CACHE_BTREE_SIMD_USE_AVX2
        case Backend::AVX2:
            return detail::avx2_upper_bound(keys, cnt, key, room);
#endif
        default:
            unsupported(backend);
    }
}

}  // namespace

bool backend_available(Backend backend) { return supported(backend); }

Backend resolve_backend(Backend backend) {
    if (backend == Backend::Auto) {
#if CACHE_BTREE_SIMD_USE_AVX2
        if (backend_available(Backend::AVX2)) {
            return Backend::AVX2;
        }
#endif
#if CACHE_BTREE_SIMD_USE_SSE2
        if (backend_available(Backend::SSE2)) {
            return Backend::SSE2;
        }
#endif
        return Backend::Scalar;
    }
    if (!supported(backend)) {
        unsupported(backend);
    }
    return backend;
}

const char* backend_name(Backend backend) {
    switch (backend) {
        case Backend::Auto:
            return "auto";
        case Backend::Scalar:
            return "scalar";
        case Backend::SSE2:
            return "sse2";
        case Backend::AVX2:
            return "avx2";
    }
    return "unknown";
}

std::size_t lower_bound_resolved(const std::int32_t* keys, std::size_t cnt,
                                 std::int32_t key, Backend backend,
                                 std::size_t room) {
    if (backend == Backend::Auto) {
        backend = resolve_backend(backend);
    }
    return dispatch_lower(keys, cnt, key, backend, effective_room(cnt, room));
}

std::size_t upper_bound_resolved(const std::int32_t* keys, std::size_t cnt,
                                 std::int32_t key, Backend backend,
                                 std::size_t room) {
    if (backend == Backend::Auto) {
        backend = resolve_backend(backend);
    }
    return dispatch_upper(keys, cnt, key, backend, effective_room(cnt, room));
}

std::size_t lower_bound(const std::int32_t* keys, std::size_t cnt,
                        std::int32_t key, Backend backend, std::size_t room) {
    return dispatch_lower(keys, cnt, key, resolve_backend(backend),
                          effective_room(cnt, room));
}

std::size_t upper_bound(const std::int32_t* keys, std::size_t cnt,
                        std::int32_t key, Backend backend, std::size_t room) {
    return dispatch_upper(keys, cnt, key, resolve_backend(backend),
                          effective_room(cnt, room));
}

}  // namespace cache_btree
