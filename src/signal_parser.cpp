#include "signal_parser.hpp"
#include "candata.h"
#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// token to string
#define STRINGIFY(x) #x
#define TOSTRING(x) STRINGIFY(x)
#define AT __FILE__ ":" TOSTRING(__LINE__)

// define a function for every tipe
#define fcp_type_generic(function)   \
function(uint64_t)                   \
function(uint32_t)                   \
function(uint16_t)                   \
function(uint8_t)                    \
function(int64_t)                    \
function(int32_t)                    \
function(int16_t)                    \
function(int8_t)                     \
function(float)                      \
function(double)

/* Taken from glib source */

/* Swap bytes in 16-bit value.  */
#define __bswap_16(x) \
    ((uint16_t)((((x) >> 8) & 0xff) | (((x)&0xff) << 8)))

/* Swap bytes in 32-bit value.  */
#define __bswap_32(x)                                     \
    ((((x)&0xff000000u) >> 24) | (((x)&0x00ff0000u) >> 8) \
        | (((x)&0x0000ff00u) << 8) | (((x)&0x000000ffu) << 24))

/* Swap bytes in 64-bit value.  */
#define __bswap_64(x)                         \
    ((((x)&0xff00000000000000ull) >> 56)      \
        | (((x)&0x00ff000000000000ull) >> 40) \
        | (((x)&0x0000ff0000000000ull) >> 24) \
        | (((x)&0x000000ff00000000ull) >> 8)  \
        | (((x)&0x00000000ff000000ull) << 8)  \
        | (((x)&0x0000000000ff0000ull) << 24) \
        | (((x)&0x000000000000ff00ull) << 40) \
        | (((x)&0x00000000000000ffull) << 56))

/** @def get_bit(word, pos) (word >> pos) & 0x1
 * Get a bit from a bitfield
 */
#define get_bit(word, pos) (word >> pos) & 0x1

/** @def can_word(msg) (*((uint64_t *) (msg.data)))
 *  Convert CanData to uint64_t word with data contents.
 */
#define can_word(msg) ( \
    ((uint64_t)(msg.get_data(0))) | ((uint64_t)(msg.get_data(1)) << 16) | ((uint64_t)(msg.get_data(2)) << 32) | ((uint64_t)(msg.get_data(3)) << 48))
#define cast_double(ptr) *((double*)(ptr))
#define cast_float(ptr) *((float*)(ptr))

#define get_bitfield_little_endian(data, signal) (((data) >> (signal.start)) & bitmask(signal.length))
#define set_bitfield_little_endian(data, signal) (((uint64_t)data) << signal.start)

#define get_bitfield_big_endian(data, signal) ((__bswap_64(word) >> (64 - signal.length - signal.start)) & bitmask(signal.length))
#define set_bitfield_big_endian(data, signal) (__bswap_64((word) << (64 - signal.length - signal.start)))

// uint64_t apply_linear_uint64_t(uint64_t bitfield, fcp_signal_t signal);
// int64_t apply_linear_int64_t(int64_t bitfield, fcp_signal_t signal);
// double apply_linear_double(double bitfield, fcp_signal_t signal);
// float apply_linear_float(float bitfield, fcp_signal_t signal);
// int64_t bitfield_sign_conv(uint64_t bitfield, fcp_signal_t signal);

/** @fn uint64_t bitmask(unsigned length)
 *  @brief Generate a bitmask with length bits set to 1.
 *  @param length Size of the bit mask
 */
uint64_t bitmask(unsigned length)
{
    if (length >= 64) {
        return 0xffffffffffffffffULL;
    } else {
        return (1ULL << length) - 1;
    }
}

#define apply_linear(type)                                                                          \
    type apply_linear_##type(type bitfield, fcp_signal_t signal);                                   \
    type apply_linear_##type(type bitfield, fcp_signal_t signal)                                    \
    {                                                                                               \
        if (signal.scale == 1.0) {                                                                  \
            return (type)(bitfield + (type)signal.offset);                                          \
        } else {                                                                                    \
            /*printf("apply_linear_" STRINGIFY(type)": %lld \n", (unsigned long long) bitfield); */ \
            return (type)(signal.scale * ((double)bitfield) + signal.offset);                       \
        }                                                                                           \
    }

fcp_type_generic(apply_linear)

    /** @fn int64_t bitfield_sign_conv(uint64_t bitfield, unsigned length)
     *  @brief change sign of a 64 bit signed number
     *  @param bitfield The number.
     *  @param length Size of the number
     */
    int64_t bitfield_sign_conv(uint64_t bitfield, fcp_signal_t signal);
int64_t bitfield_sign_conv(uint64_t bitfield, fcp_signal_t signal)
{
    if (get_bit(bitfield, (signal.length - 1))) {
        return (int64_t)((0xFFFFFFFFFFFFFFFFUL << signal.length) | (bitfield));
    } else {
        return (int64_t)bitfield;
    }
}

/**
 * @fn uint64_t encode_endian_conv(uint64_t word, fcp_signal_t signal);
 * @brief Encode a signal with a given endianess
 * @param word The word to encode
 * @param signal The signal configuration
 */
uint64_t encode_endian_conv(uint64_t word, fcp_signal_t signal);
uint64_t encode_endian_conv(uint64_t word, fcp_signal_t signal)
{
    // Keep only the signal's own bits, so the sign bits of a negative value do not spill into the signals above it
    word &= bitmask(signal.length);

    if (signal.endianess != FCP_BIG) {
        return set_bitfield_little_endian(word, signal);
    } else {
        return set_bitfield_big_endian(word, signal);
    }
}

/**
 * @fn uint64_t decode_endian_conv(uint64_t word, fcp_signal_t signal);
 * @brief Decode a signal with a given endianess
 * @param word The word to decode
 * @param signal The signal to decode
 */
uint64_t decode_endian_conv(uint64_t word, fcp_signal_t signal);
uint64_t decode_endian_conv(uint64_t word, fcp_signal_t signal)
{
    if (signal.endianess != FCP_BIG) {
        return get_bitfield_little_endian(word, signal);
    } else {
        return get_bitfield_big_endian(word, signal);
    }
}

// clang format off
#define decode_signal(_type)                                          \
    _type fcp_decode_signal_##_type(CanData msg, fcp_signal_t signal) \
    {                                                                 \
        switch (signal.type) {                                        \
        case FCP_UNSIGNED:                                            \
            return (_type)apply_linear_##_type(                       \
                decode_endian_conv((uint64_t)                         \
                                       can_word(msg),                 \
                    signal),                                          \
                signal);                                              \
        case FCP_SIGNED:                                              \
            return (_type)apply_linear_##_type(                       \
                bitfield_sign_conv(                                   \
                    decode_endian_conv(                               \
                        can_word(msg), signal),                       \
                    signal),                                          \
                signal);                                              \
        case FCP_FLOAT:                                               \
            return (_type)apply_linear_double(                        \
                decode_endian_conv(                                   \
                    can_word(msg), signal),                           \
                signal);                                              \
        case FCP_DOUBLE:                                              \
            return (_type)apply_linear_double(                        \
                bitfield_sign_conv(                                   \
                    decode_endian_conv(                               \
                        can_word(msg), signal),                       \
                    signal),                                          \
                signal);                                              \
        default:                                                      \
            return 0;                                                 \
        }                                                             \
    }

fcp_type_generic(decode_signal)

/** @fn uint64_t encode_saturate_unsigned(double value, unsigned length)
 *  @brief Round a scaled value to the nearest integer, halfway cases away from zero, and saturate it
 *  to the range of an unsigned signal, [0, 2^length - 1]. NaN is encoded as 0.
 *  @param value The value, already scaled and offset.
 *  @param length Size of the signal
 */
uint64_t encode_saturate_unsigned(double value, unsigned length);
uint64_t encode_saturate_unsigned(double value, unsigned length)
{
    // Rounded as a double, so the cast below is in range up to 2^64 rather than up to 2^63
    double raw = round(value);
    if (!(raw > 0)) { // negative or NaN
        return 0;
    }
    if (raw >= ldexp(1.0, length)) {
        return bitmask(length);
    }
    return (uint64_t)raw;
}

/** @fn int64_t encode_saturate_signed(double value, unsigned length)
 *  @brief Round a scaled value to the nearest integer, halfway cases away from zero, and saturate it
 *  to the range of a signed signal, [-2^(length - 1), 2^(length - 1) - 1]. NaN is encoded as 0.
 *  @param value The value, already scaled and offset.
 *  @param length Size of the signal
 */
int64_t encode_saturate_signed(double value, unsigned length);
int64_t encode_saturate_signed(double value, unsigned length)
{
    double raw = round(value);
    double limit = ldexp(1.0, length - 1);
    if (isnan(raw)) {
        return 0;
    }
    if (raw < -limit) {
        return (int64_t)-limit;
    }
    if (raw >= limit) {
        return (int64_t)bitmask(length - 1);
    }
    return (int64_t)raw;
}

// Integer signals are scaled as a double and only then rounded, so the fraction of the value is not lost.
// A value beyond the range of the signal is saturated to it, instead of wrapping around
#define encode_signal(_type)                                                            \
    uint64_t fcp_encode_signal_##_type(_type value, fcp_signal_t signal)                \
    {                                                                                   \
        signal.scale = 1 / signal.scale;                                                \
        signal.offset = -signal.offset * signal.scale;                                  \
        uint64_t word = 0;                                                              \
        double d32 = 0, d64 = 0;                                                        \
        switch (signal.type) {                                                          \
        case FCP_UNSIGNED:                                                              \
            return encode_endian_conv(encode_saturate_unsigned(                         \
                apply_linear_double((double)value, signal), signal.length), signal);    \
        case FCP_SIGNED:                                                                \
            return encode_endian_conv((uint64_t)encode_saturate_signed(                 \
                apply_linear_double((double)value, signal), signal.length), signal);    \
        case FCP_FLOAT:                                                                 \
            d32 = apply_linear_double(value, signal);                                   \
            memcpy(&word, &d32, sizeof(uint32_t));                                      \
            return encode_endian_conv(word, signal);                                    \
        case FCP_DOUBLE:                                                                \
            d64 = apply_linear_double(value, signal);                                   \
            memcpy(&word, &d64, sizeof(uint64_t));                                      \
            return encode_endian_conv(word, signal);                                    \
        default:                                                                        \
            return 0;                                                                   \
        }                                                                               \
        return 0;                                                                       \
    }

    fcp_type_generic(encode_signal)

// clang-format on
#ifdef __cplusplus
}
#endif
