// SPDX-License-Identifier: MIT
#include "string.h"

extern "C" void* memcpy(void* target, const void* source, size_t count) {
    auto* out = static_cast<unsigned char*>(target);
    const auto* in = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
    return target;
}

extern "C" void* memset(void* target, int value, size_t count) {
    auto* out = static_cast<unsigned char*>(target);
    for (size_t i = 0; i < count; ++i) out[i] = static_cast<unsigned char>(value);
    return target;
}

namespace {
unsigned magnitude(int value) {
    return value < 0 ? 0u - static_cast<unsigned>(value) : static_cast<unsigned>(value);
}

unsigned divide(unsigned value, unsigned divisor, unsigned& remainder) {
    unsigned quotient = 0;
    remainder = value;
    if (divisor == 0) return 0;
    for (int bit = 31; bit >= 0; --bit) {
        if ((remainder >> bit) < divisor) continue;
        remainder -= divisor << bit;
        quotient |= 1u << bit;
    }
    return quotient;
}

int signedResult(unsigned value, bool negative) {
    return static_cast<int>(negative ? 0u - value : value);
}
}

// The SDK wire codec's signed quotient/remainder, without linking a hosted runtime.
extern "C" int __divsi3(int value, int divisor) {
    unsigned remainder;
    const unsigned quotient = divide(magnitude(value), magnitude(divisor), remainder);
    return signedResult(quotient, (value < 0) != (divisor < 0));
}

extern "C" int __modsi3(int value, int divisor) {
    unsigned remainder;
    divide(magnitude(value), magnitude(divisor), remainder);
    return signedResult(remainder, value < 0);
}
