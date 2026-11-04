#include "cache_btree/simd_search.hpp"

#include <cstring>
#include <stdexcept>
#include <string>

#if defined(cache_btree_SIMD_SCALAR_ONLY)
#define cache_btree_SIMD_USE_SSE2 0
#define cache_btree_SIMD_USE_AVX2 0
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
// GCC and Clang both provide GNU-style function targeting. Clang defines
// __GNUC__ too. AVX needs OS-enabled XMM/YMM state, SSE2 needs XMM state.
#define cache_btree_SIMD_USE_SSE2 1
#if defined(cache_btree_SIMD_DISABLE_AVX2)
#define cache_btree_SIMD_USE_AVX2 0
#else
#define cache_btree_SIMD_USE_AVX2 1
#endif
#define cache_btree_SIMD_TARGET(isa) __attribute__((target(isa)))
#include <immintrin.h>
#else
#define cache_btree_SIMD_USE_SSE2 0
#define cache_btree_SIMD_USE_AVX2 0
#endif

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

#if cache_btree_SIMD_USE_SSE2

constexpr std::size_t kSse2Width = 4;
constexpr unsigned kSse2Full = (1u << kSse2Width) - 1u;

unsigned sse2_lane_mask(std::size_t valid) {
    return valid >= kSse2Width ? kSse2Full
                               : (1u << static_cast<unsigned>(valid)) - 1u;
}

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

cache_btree_SIMD_TARGET("sse2")
std::size_t sse2_lower_bound(const std::int32_t* keys, std::size_t cnt,
                             std::int32_t key, std::size_t room) {
    const __m128i needle = _mm_set1_epi32(key);
    std::size_t i = 0;
    while (i < cnt && i + kSse2Width <= room) {
        __m128i values;
        std::memcpy(&values, keys + i, sizeof(values));
        const unsigned valid = sse2_lane_mask(cnt - i < kSse2Width
                                                  ? cnt - i
                                                  : kSse2Width);
        const unsigned less = static_cast<unsigned>(_mm_movemask_ps(
                                  _mm_castsi128_ps(_mm_cmpgt_epi32(needle, values)))) &
                              valid;
        if (less != valid) {
            return i + static_cast<std::size_t>(__builtin_ctz(~less & valid));
        }
        if (valid != kSse2Full) {
            return cnt;
        }
        i += kSse2Width;
    }
    for (; i < cnt && keys[i] < key; ++i) {
    }
    return i;
}

cache_btree_SIMD_TARGET("sse2")
std::size_t sse2_upper_bound(const std::int32_t* keys, std::size_t cnt,
                             std::int32_t key, std::size_t room) {
    const __m128i needle = _mm_set1_epi32(key);
    std::size_t i = 0;
    while (i < cnt && i + kSse2Width <= room) {
        __m128i values;
        std::memcpy(&values, keys + i, sizeof(values));
        const unsigned valid = sse2_lane_mask(cnt - i < kSse2Width
                                                  ? cnt - i
                                                  : kSse2Width);
        const unsigned greater = static_cast<unsigned>(_mm_movemask_ps(
                                     _mm_castsi128_ps(_mm_cmpgt_epi32(values, needle)))) &
                                 valid;
        if (greater != 0) {
            return i + static_cast<std::size_t>(__builtin_ctz(greater));
        }
        if (valid != kSse2Full) {
            return cnt;
        }
        i += kSse2Width;
    }
    for (; i < cnt && keys[i] <= key; ++i) {
    }
    return i;
}

#endif  // cache_btree_SIMD_USE_SSE2

#if cache_btree_SIMD_USE_AVX2

constexpr std::size_t kAvx2Width = 8;
constexpr unsigned kAvx2Full = (1u << kAvx2Width) - 1u;

unsigned avx2_lane_mask(std::size_t valid) {
    return valid >= kAvx2Width ? kAvx2Full
                               : (1u << static_cast<unsigned>(valid)) - 1u;
}

bool cpu_os_support_avx2() {
    __builtin_cpu_init();
    // GCC/Clang CPU feature detection includes OSXSAVE/XCR0 checks for AVX.
    return __builtin_cpu_supports("avx2");
}

cache_btree_SIMD_TARGET("avx2")
std::size_t avx2_lower_bound(const std::int32_t* keys, std::size_t cnt,
                             std::int32_t key, std::size_t room) {
    const __m256i needle = _mm256_set1_epi32(key);
    std::size_t i = 0;
    while (i < cnt && i + kAvx2Width <= room) {
        __m256i values;
        std::memcpy(&values, keys + i, sizeof(values));
        const unsigned valid = avx2_lane_mask(cnt - i < kAvx2Width
                                                  ? cnt - i
                                                  : kAvx2Width);
        const unsigned less = static_cast<unsigned>(_mm256_movemask_ps(
                                  _mm256_castsi256_ps(_mm256_cmpgt_epi32(needle, values)))) &
                              valid;
        if (less != valid) {
            return i + static_cast<std::size_t>(__builtin_ctz(~less & valid));
        }
        if (valid != kAvx2Full) {
            return cnt;
        }
        i += kAvx2Width;
    }
    for (; i < cnt && keys[i] < key; ++i) {
    }
    return i;
}

cache_btree_SIMD_TARGET("avx2")
std::size_t avx2_upper_bound(const std::int32_t* keys, std::size_t cnt,
                             std::int32_t key, std::size_t room) {
    const __m256i needle = _mm256_set1_epi32(key);
    std::size_t i = 0;
    while (i < cnt && i + kAvx2Width <= room) {
        __m256i values;
        std::memcpy(&values, keys + i, sizeof(values));
        const unsigned valid = avx2_lane_mask(cnt - i < kAvx2Width
                                                  ? cnt - i
                                                  : kAvx2Width);
        const unsigned greater = static_cast<unsigned>(_mm256_movemask_ps(
                                     _mm256_castsi256_ps(_mm256_cmpgt_epi32(values, needle)))) &
                                 valid;
        if (greater != 0) {
            return i + static_cast<std::size_t>(__builtin_ctz(greater));
        }
        if (valid != kAvx2Full) {
            return cnt;
        }
        i += kAvx2Width;
    }
    for (; i < cnt && keys[i] <= key; ++i) {
    }
    return i;
}

#endif  // cache_btree_SIMD_USE_AVX2

bool supported(Backend backend) {
    switch (backend) {
        case Backend::Auto:
        case Backend::Scalar:
            return true;
        case Backend::SSE2:
#if cache_btree_SIMD_USE_SSE2
            {
                static const bool available = cpu_supports_sse2();
                return available;
            }
#else
            return false;
#endif
        case Backend::AVX2:
#if cache_btree_SIMD_USE_AVX2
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
#if cache_btree_SIMD_USE_SSE2
        case Backend::SSE2:
            return sse2_lower_bound(keys, cnt, key, room);
#endif
#if cache_btree_SIMD_USE_AVX2
        case Backend::AVX2:
            return avx2_lower_bound(keys, cnt, key, room);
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
#if cache_btree_SIMD_USE_SSE2
        case Backend::SSE2:
            return sse2_upper_bound(keys, cnt, key, room);
#endif
#if cache_btree_SIMD_USE_AVX2
        case Backend::AVX2:
            return avx2_upper_bound(keys, cnt, key, room);
#endif
        default:
            unsupported(backend);
    }
}

}  // namespace

bool backend_available(Backend backend) { return supported(backend); }

Backend resolve_backend(Backend backend) {
    if (backend == Backend::Auto) {
#if cache_btree_SIMD_USE_AVX2
        if (backend_available(Backend::AVX2)) {
            return Backend::AVX2;
        }
#endif
#if cache_btree_SIMD_USE_SSE2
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
