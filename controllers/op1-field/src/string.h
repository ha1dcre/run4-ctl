#pragma once
#include <stddef.h>

extern "C" void* memcpy(void* target, const void* source, size_t count);
extern "C" void* memset(void* target, int value, size_t count);
