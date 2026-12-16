#pragma once

#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/Simd.h"

#include <cstdint>
#include <type_traits>

#if defined(__GNUC__) || defined(__clang__)
#define ELECTRY_FORCE_INLINE __attribute__((always_inline)) inline
#else
#define ELECTRY_FORCE_INLINE inline
#endif

namespace electry
{

// Barrier-free 2-lane SIMD float pair (alignof == 4) from ProtocodusDSP,
// avoiding KeepFloat2Width inline-asm barriers (~13% CPU regression in
// StratString's 96 kHz loop) while keeping SSE/NEON alignment safe on x86_64.
using Float2 = protocodus::dsp::math::Float2Fast;
static_assert(sizeof(Float2) == 8 && alignof(Float2) == 4, "Float2 ABI");
using Double2 = protocodus::dsp::math::Double2;

template <typename To, typename From>
[[nodiscard]] ELECTRY_FORCE_INLINE To bitCast(const From& from) noexcept
{
    static_assert(sizeof(To) == sizeof(From), "bitCast sizes must match");
    static_assert(std::is_trivially_copyable<To>::value
                  && std::is_trivially_copyable<From>::value,
                  "bitCast requires trivially copyable types");
    To to;
    protocodus::dsp::math::MemCopy(&to, &from, sizeof(to));
    return to;
}

namespace detail
{
template <typename T> struct FloatBits;
template <> struct FloatBits<float>
{
    using UInt = std::uint32_t;
};
template <> struct FloatBits<double>
{
    using UInt = std::uint64_t;
};
} // namespace detail

template <typename T>
[[nodiscard]] ELECTRY_FORCE_INLINE T scalarAbs(T value) noexcept
{
    if constexpr (std::is_integral<T>::value)
    {
        if constexpr (std::is_signed<T>::value)
        {
            using Unsigned = typename std::make_unsigned<T>::type;
            return value < 0 ? static_cast<T>(Unsigned(0) - static_cast<Unsigned>(value)) : value;
        }
        else
            return value;
    }
    else
        return protocodus::dsp::math::Abs(value);
}

template <typename T>
[[nodiscard]] inline bool isFinite(T value) noexcept
{
    return protocodus::dsp::math::IsFinite(value);
}

[[nodiscard]] inline double sanitizeClamped(double value, double low, double high,
                                            double fallback) noexcept
{
    if (!protocodus::dsp::math::IsFinite(value))
        return fallback;
    return protocodus::dsp::math::Clamp(value, low, high);
}

[[nodiscard]] inline double sanitizeSampleRate(double rate) noexcept
{
    if (!protocodus::dsp::math::IsFinite(rate) || rate <= 0.0)
        return 44100.0;
    return protocodus::dsp::math::Clamp(rate, 8000.0, 384000.0);
}

template <typename T>
[[nodiscard]] inline T copySign(T value, T sign) noexcept
{
    return protocodus::dsp::math::Copysign(value, sign);
}

template <typename T>
[[nodiscard]] ELECTRY_FORCE_INLINE T scalarFloor(T value) noexcept
{
    if constexpr (std::is_same<T, float>::value)
        return static_cast<float>(protocodus::dsp::math::Floor(static_cast<double>(value)));
    else
        return protocodus::dsp::math::Floor(value);
}

// C++20 lerp's endpoint and monotonicity guarantees, including extrapolation.
template <typename T>
[[nodiscard]] constexpr T monotonicLerp(T a, T b, T t) noexcept
{
    return protocodus::dsp::math::MonotonicLerp(a, b, t);
}

} // namespace electry
