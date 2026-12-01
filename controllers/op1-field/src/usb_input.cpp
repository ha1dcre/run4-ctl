// SPDX-License-Identifier: MIT
#include <stddef.h>
#include <stdint.h>
#include "../vendor/r4p.h"

extern "C" void run4_usb_stock(unsigned port, const void* packets, int length) asm("run4_usb_stock");
extern "C" void run4_usb_filter(unsigned port, const uint32_t* packets, int length) asm("run4_usb_filter");

unsigned field_rx_generation();
void field_rx_enqueue(const uint8_t* bytes, unsigned length, unsigned generation);

namespace {
constexpr unsigned usbDevicePort = 0xa5bd0000u;
constexpr unsigned usbBatchMax = 512;
constexpr uint32_t prefix = 0x527df004u; // USB cable 0, CIN 4, then F0 7D 52

enum ReceiveState : unsigned { idle, candidate, ours, discard };
static ReceiveState state;
static unsigned size, generation;
static uint8_t frame[R4P_FRAME_MAX];
static uint32_t passthrough[usbBatchMax / 4 + 1];

unsigned payloadSize(unsigned cin, uint32_t packet) {
    // CIN 5 is also used for one-byte system common messages.
    if (cin == 5) return ((packet >> 8) & 255u) == 0xf7u ? 1u : 0u;
    if (cin == 6) return 2;
    return cin == 4 || cin == 7 ? 3 : 0;
}

void processBytes(uint32_t packet, unsigned count, bool end) {
    if (state == ours && size + count <= sizeof frame) {
        for (unsigned i = 0; i < count; ++i) {
            packet >>= 8;
            frame[size++] = static_cast<uint8_t>(packet);
        }
        if (end && frame[size - 1] == 0xf7 && generation)
            field_rx_enqueue(frame, size, generation);
    } else {
        state = discard;
    }
    if (end) state = idle;
}

void startFrame(uint32_t packet, unsigned count, bool end) {
    frame[0] = 0xf0;
    frame[1] = 0x7d;
    frame[2] = 0x52;
    size = 3;
    generation = field_rx_generation();
    state = generation ? ours : discard;
    processBytes(packet, count, end);
}
} // namespace

// Called by the firmware on the USB interrupt. No app callbacks, MIDI
// writes, or rendering here. Remove only RUN4's cable-zero SysEx packets.
extern "C" void run4_usb_filter(unsigned port, const uint32_t* packets, int length) {
    if (port != usbDevicePort || length <= 0 || length > int(usbBatchMax) || (length & 3)) {
        run4_usb_stock(port, packets, length);
        return;
    }

    unsigned pending = 0;
    for (unsigned i = 0; i < unsigned(length) / 4; ++i) {
        const uint32_t packet = packets[i];
        if ((packet & 0xf0u) != 0) {
            passthrough[pending++] = packet;
            continue;
        }
        const unsigned cin = packet & 15u;
        const unsigned count = payloadSize(cin, packet);
        const unsigned first = (packet >> 8) & 255u;
        const bool begin = count && first == 0xf0;
        const bool end = cin != 4;
        if (state == candidate && cin != 15) {
            if (count && first == 0x34) {
                startFrame(packet, count, end);
                continue;
            }
            passthrough[pending++] = prefix;
            state = idle;
        }

        if (packet == prefix) {
            state = candidate;
        } else if ((state == ours || state == discard) && count && !begin) {
            processBytes(packet, count, end);
        } else {
            if (cin != 15) state = idle;
            passthrough[pending++] = packet;
        }
    }

    if (pending) {
        // A prefix held from a previous batch can add at most one packet.
        // Keep the stock path's maximum transfer length in that case.
        if (pending > usbBatchMax / 4) {
            run4_usb_stock(port, passthrough, usbBatchMax);
            run4_usb_stock(port, passthrough + usbBatchMax / 4, 4);
        } else {
            run4_usb_stock(port, passthrough, static_cast<int>(pending * 4));
        }
    }
}
