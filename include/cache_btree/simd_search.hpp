#ifndef CACHE_BTREE_SIMD_SEARCH_HPP
#define CACHE_BTREE_SIMD_SEARCH_HPP

#include <cstddef>
#include <cstdint>

// Compile-time SIMD ceiling, shared with src/simd_search.cpp. These macros are
// file-local: they are defined here (so an inlining translation unit such as
// cache_tree.cpp can see the vector kernels) and left defined, because nothing
// in this header undefines or tests them for a second time.
#if defined(CACHE_BTREE_SIMD_SCALAR_ONLY)
#define CACHE_BTREE_SIMD_USE_SSE2 0
#define CACHE_BTREE_SIMD_USE_AVX2 0
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
#define CACHE_BTREE_SIMD_USE_SSE2 1
#if defined(CACHE_BTREE_SIMD_DISABLE_AVX2)
#define CACHE_BTREE_SIMD_USE_AVX2 0
#else
#define CACHE_BTREE_SIMD_USE_AVX2 1
#endif
#define CACHE_BTREE_SIMD_TARGET(isa) __attribute__((target(isa)))
#include <immintrin.h>
#else
#define CACHE_BTREE_SIMD_USE_SSE2 0
#define CACHE_BTREE_SIMD_USE_AVX2 0
#endif

#if defined(CACHE_BTREE_SIMD_USE_SSE2) && CACHE_BTREE_SIMD_USE_SSE2
#include <cstring>
#endif

namespace cache_btree {

namespace detail {

#if CACHE_BTREE_SIMD_USE_SSE2

constexpr std::size_t kSse2Width = 4;
constexpr unsigned kSse2Full = (1u << kSse2Width) - 1u;

inline unsigned sse2_lane_mask(std::size_t valid) {
    return valid >= kSse2Width ? kSse2Full
                               : (1u << static_cast<unsigned>(valid)) - 1u;
}

// Inline so callers that know cnt and room at compile time can fold the loop
// guard and the lane mask, which removes the per-node call and the runtime
// shift from the hot path.
CACHE_BTREE_SIMD_TARGET("sse2")
inline std::size_t sse2_lower_bound(const std::int32_t* keys, std::size_t cnt,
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

CACHE_BTREE_SIMD_TARGET("sse2")
inline std::size_t sse2_upper_bound(const std::int32_t* keys, std::size_t cnt,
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

#endif  // CACHE_BTREE_SIMD_USE_SSE2

#if CACHE_BTREE_SIMD_USE_AVX2

constexpr std::size_t kAvx2Width = 8;
constexpr unsigned kAvx2Full = (1u << kAvx2Width) - 1u;

inline unsigned avx2_lane_mask(std::size_t valid) {
    return valid >= kAvx2Width ? kAvx2Full
                               : (1u << static_cast<unsigned>(valid)) - 1u;
}

CACHE_BTREE_SIMD_TARGET("avx2")
inline std::size_t avx2_lower_bound(const std::int32_t* keys, std::size_t cnt,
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

CACHE_BTREE_SIMD_TARGET("avx2")
inline std::size_t avx2_upper_bound(const std::int32_t* keys, std::size_t cnt,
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

#endif  // CACHE_BTREE_SIMD_USE_AVX2

// Const-capacity kernels: the node has room for Capacity keys and at least
// Capacity readable int32s from `keys`; `count` is the number of keys actually
// in use. Capacity drives the (compile-time) load/unroll shape; count drives the
// runtime lane mask, which is what makes a partially filled node correct. Both
// are needed — masking at Capacity alone is wrong whenever count < Capacity.
#if CACHE_BTREE_SIMD_USE_SSE2
template <std::size_t Capacity>
CACHE_BTREE_SIMD_TARGET("sse2")
inline std::size_t sse2_lower_bound_c(const std::int32_t* keys, std::size_t count,
                                      std::int32_t key, std::size_t room) {
    if constexpr (Capacity <= kSse2Width) {
        const __m128i needle = _mm_set1_epi32(key);
        __m128i values;
        std::memcpy(&values, keys, sizeof(values));
        const unsigned valid = sse2_lane_mask(count < kSse2Width ? count : kSse2Width);
        const unsigned less = static_cast<unsigned>(_mm_movemask_ps(
                                  _mm_castsi128_ps(_mm_cmpgt_epi32(needle, values)))) & valid;
        if (less != valid) return static_cast<std::size_t>(__builtin_ctz(~less & valid));
        for (std::size_t i = kSse2Width; i < count; ++i) if (keys[i] >= key) return i;
        return count;
    } else {
        return sse2_lower_bound(keys, count, key, room);
    }
}

template <std::size_t Capacity>
CACHE_BTREE_SIMD_TARGET("sse2")
inline std::size_t sse2_upper_bound_c(const std::int32_t* keys, std::size_t count,
                                      std::int32_t key, std::size_t room) {
    if constexpr (Capacity <= kSse2Width) {
        const __m128i needle = _mm_set1_epi32(key);
        __m128i values;
        std::memcpy(&values, keys, sizeof(values));
        const unsigned valid = sse2_lane_mask(count < kSse2Width ? count : kSse2Width);
        const unsigned greater = static_cast<unsigned>(_mm_movemask_ps(
                                     _mm_castsi128_ps(_mm_cmpgt_epi32(values, needle)))) & valid;
        if (greater != 0) return static_cast<std::size_t>(__builtin_ctz(greater));
        for (std::size_t i = kSse2Width; i < count; ++i) if (keys[i] > key) return i;
        return count;
    } else {
        return sse2_upper_bound(keys, count, key, room);
    }
}
#endif  // CACHE_BTREE_SIMD_USE_SSE2

#if CACHE_BTREE_SIMD_USE_AVX2
template <std::size_t Capacity>
CACHE_BTREE_SIMD_TARGET("avx2")
inline std::size_t avx2_lower_bound_c(const std::int32_t* keys, std::size_t count,
                                      std::int32_t key, std::size_t room) {
    if constexpr (Capacity < kAvx2Width) {
        const __m256i needle = _mm256_set1_epi32(key);
        __m256i values;
        std::memcpy(&values, keys, sizeof(values));
        const unsigned valid = avx2_lane_mask(count < kAvx2Width ? count : kAvx2Width);
        const unsigned less = static_cast<unsigned>(_mm256_movemask_ps(
                                  _mm256_castsi256_ps(_mm256_cmpgt_epi32(needle, values)))) & valid;
        if (less != valid) return static_cast<std::size_t>(__builtin_ctz(~less & valid));
        return count;
    } else {
        return avx2_lower_bound(keys, count, key, room);
    }
}

template <std::size_t Capacity>
CACHE_BTREE_SIMD_TARGET("avx2")
inline std::size_t avx2_upper_bound_c(const std::int32_t* keys, std::size_t count,
                                      std::int32_t key, std::size_t room) {
    if constexpr (Capacity < kAvx2Width) {
        const __m256i needle = _mm256_set1_epi32(key);
        __m256i values;
        std::memcpy(&values, keys, sizeof(values));
        const unsigned valid = avx2_lane_mask(count < kAvx2Width ? count : kAvx2Width);
        const unsigned greater = static_cast<unsigned>(_mm256_movemask_ps(
                                     _mm256_castsi256_ps(_mm256_cmpgt_epi32(values, needle)))) & valid;
        if (greater != 0) return static_cast<std::size_t>(__builtin_ctz(greater));
        return count;
    } else {
        return avx2_upper_bound(keys, count, key, room);
    }
}
#endif  // CACHE_BTREE_SIMD_USE_AVX2

}  // namespace detail

enum class Backend { Auto, Scalar, SSE2, AVX2 };

// Auto and Scalar are always available. Availability of SIMD backends depends
// on the compiler, target architecture, CPU, and OS-enabled register state.
bool backend_available(Backend backend);

// Resolve Auto to the best available backend. An unavailable or invalid forced
// backend throws std::invalid_argument. Resolve once when constructing a tree.
Backend resolve_backend(Backend backend);

// Returns "unknown" for an invalid enumerator.
const char* backend_name(Backend backend);

// keys[0..cnt) must be initialized, sorted in signed int32_t order and
// accessible. keys may be null when cnt is zero. Returns cnt if no match exists.
//
// room is the number of int32_t elements that may be read starting at keys and
// must be at least cnt; zero means exactly cnt. A larger room lets a SIMD
// backend issue one full-width load when fewer than a vector width of keys
// remain, provided every lane at or beyond cnt is masked out. The extra
// elements may be any initialized int32_t values (including metadata or slots)
// because they never affect the result. Callers must guarantee they are
// readable and initialized.
//
// These functions accept Auto or a resolved backend; forcing an unavailable or
// invalid backend throws std::invalid_argument rather than executing it.
std::size_t lower_bound(const std::int32_t* keys, std::size_t cnt,
                        std::int32_t key, Backend backend,
                        std::size_t room = 0);
std::size_t upper_bound(const std::int32_t* keys, std::size_t cnt,
                        std::int32_t key, Backend backend,
                        std::size_t room = 0);

// Same contracts, but backend must already be resolved (never Auto). These skip
// feature detection and are intended for hot paths such as tree node scans.
std::size_t lower_bound_resolved(const std::int32_t* keys, std::size_t cnt,
                                 std::int32_t key, Backend backend,
                                 std::size_t room = 0);
std::size_t upper_bound_resolved(const std::int32_t* keys, std::size_t cnt,
                                 std::int32_t key, Backend backend,
                                 std::size_t room = 0);

// Const-capacity variants for hot paths. Capacity is the node's compile-time
// key capacity; count is the number of keys in use (runtime). Both are required:
// Capacity selects the load/unroll shape, count masks lanes past the live keys.
// The backend must already be resolved; Auto falls back to the out-of-line path.
template <std::size_t Capacity>
inline std::size_t lower_bound_const(const std::int32_t* keys, std::size_t count,
                                     std::int32_t key, Backend backend,
                                     std::size_t room) {
    switch (backend) {
#if CACHE_BTREE_SIMD_USE_AVX2
        case Backend::AVX2:
            return detail::avx2_lower_bound_c<Capacity>(keys, count, key, room);
#endif
#if CACHE_BTREE_SIMD_USE_SSE2
        case Backend::SSE2:
            return detail::sse2_lower_bound_c<Capacity>(keys, count, key, room);
#endif
        default:
            return lower_bound_resolved(keys, count, key, backend, room);
    }
}

// Upper-bound twin of lower_bound_const (first index with keys[i] > key).
template <std::size_t Capacity>
inline std::size_t upper_bound_const(const std::int32_t* keys, std::size_t count,
                                     std::int32_t key, Backend backend,
                                     std::size_t room) {
    switch (backend) {
#if CACHE_BTREE_SIMD_USE_AVX2
        case Backend::AVX2:
            return detail::avx2_upper_bound_c<Capacity>(keys, count, key, room);
#endif
#if CACHE_BTREE_SIMD_USE_SSE2
        case Backend::SSE2:
            return detail::sse2_upper_bound_c<Capacity>(keys, count, key, room);
#endif
        default:
            return upper_bound_resolved(keys, count, key, backend, room);
    }
}

}  // namespace cache_btree

#endif  // CACHE_BTREE_SIMD_SEARCH_HPP
