// SPDX-License-Identifier: MIT
#include "platform.hpp"

namespace {
constexpr uintptr_t usbMode = 0x8401bd68u;
constexpr uintptr_t usbConfigured = 0x84009cd8u;
constexpr uintptr_t midiRing = 0x849a947cu;
constexpr unsigned midiRingWords = 8192;
constexpr unsigned stockReserve = 512;

unsigned readWord(uintptr_t address) {
    return *reinterpret_cast<const volatile unsigned*>(address);
}
}

bool field_usb_ready() {
    return readWord(usbConfigured) != 0 && readWord(usbMode) == 1;
}

bool field_usb_send(const uint8_t packets[][4], size_t count) {
    if (!field_usb_ready()) return false;
    const unsigned room = readWord(midiRing + 4) + midiRingWords - readWord(midiRing + 0x8014);
    if (room > midiRingWords || count + stockReserve >= room) return false;
    // The firmware copies packets into its ring and serializes that copy with its other writers.
    using MidiOut = void (*)(int, const void*, unsigned);
    reinterpret_cast<MidiOut>(0x8d4e5cb8u)(0, packets, static_cast<unsigned>(count * 4));
    return true;
}

unsigned field_irq_lock() {
    unsigned mask;
    asm volatile("CLI %0;" : "=d"(mask) :: "memory");
    return mask;
}

void field_irq_unlock(unsigned mask) {
    asm volatile("STI %0;" :: "d"(mask) : "memory");
}
