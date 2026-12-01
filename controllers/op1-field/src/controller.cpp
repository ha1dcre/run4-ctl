// SPDX-License-Identifier: MIT
#include "build_r6e_card.h"
#include "display.hpp"
#include "platform.hpp"
#include "string.h"
#include "../vendor/run4ctl_transport.h"

extern "C" const Op1fCard op1f_card_run4_field OP1F_NAMED("op1f_card_run4_field");
extern "C" void run4_field_frame(const Op1fFrame*) OP1F_NAMED("run4_field_frame");
extern "C" int run4_field_input(const Op1fInput*) OP1F_NAMED("run4_field_input");

namespace {
constexpr unsigned inputSize = 128;
constexpr unsigned rxSize = 16;
constexpr unsigned midiChannel = 0;
constexpr unsigned firstNote = 53; // the Field's two-octave keyboard, before RUN4's octave offset
constexpr unsigned noButton = 255;

constexpr uint8_t piano[] = {
    39, 13, 40, 14, 41, 15, 42, 28, 32, 29, 22, 30,
    31, 23, 48, 24, 49, 25, 50, 51, 26, 52, 27, 53
};
constexpr unsigned noteCount = sizeof piano;

enum Action : unsigned { button, encoder, note, select, cancel, stop, resync, shiftEdge };

struct InputRing {
    volatile unsigned read, write, lost;
    unsigned events[inputSize];
};

struct IncomingFrame {
    unsigned length, generation;
    uint8_t bytes[R4P_FRAME_MAX];
};

struct ReceiveRing {
    volatile unsigned read, write, lost, enabled;
    IncomingFrame frames[rxSize];
};

static InputRing input;
static ReceiveRing receive;
static unsigned pressedEncoders; // encoder press/release and turns share the key thread
static volatile unsigned shiftHeld; // only set for Shift presses consumed by the card
static volatile HelpTab helpTab = HelpTab::closed;

struct Session {
    r4ctl_t controller;
    Display display;
    unsigned ms, closingSince, rxGeneration;
    unsigned seenInputLost, seenRxLost;
    unsigned buttons, notes;
    int glowKnob;
    unsigned glowUntil, stopAt;
    bool initialized, visible, link, closing;
};

static Session session;

void barrier() { asm volatile("" ::: "memory"); }

int sendSysEx(void*, const uint8_t* message, size_t length) {
    // All device-to-host frames are emitted by the SDK from the display thread.
    alignas(4) uint8_t packets[48][4];
    const size_t count = r4ctl_pack_usb_midi1(0, message, length, packets, 48);
    return count && field_usb_send(packets, count);
}

int sendMIDI(void*, const uint8_t* message, size_t length) {
    alignas(4) uint8_t packet[1][4];
    const size_t count = r4ctl_pack_usb_midi1(0, message, length, packet, 1);
    return count && field_usb_send(packet, count);
}

void resetDisplay() {
    memset(&session.display, 0, sizeof session.display);
    session.display.page.cursor = R4P_CURSOR_NONE;
}

void onMessage(void*, const r4p_msg_t* message) {
    Display& d = session.display;
    switch (message->cmd) {
    case R4P_HELLO_ACK:
        resetDisplay();
        break;
    case R4P_PAGE:
        d.page = message->u.page;
        d.valueUntil = 0;
        d.hasPage = true;
        break;
    case R4P_VALUE: {
        const auto& value = message->u.value;
        if (value.slot >= R4P_NSLOTS || !d.hasPage) break;
        auto& slot = d.page.slot[value.slot];
        slot.value = value.value;
        memcpy(slot.text, value.text, sizeof slot.text);
        if (value.flags & R4P_VF_BIG) {
            d.valueSlot = value.slot;
            d.valueUntil = session.ms + 850;
        }
        break;
    }
    case R4P_FOCUS:
        d.page.cursor = message->u.focus.cursor;
        d.page.item_idx = message->u.focus.item_idx;
        d.page.item_count = message->u.focus.item_count;
        break;
    case R4P_LEDS: d.leds = message->u.leds; break;
    case R4P_STATUS:
        d.status = message->u.status;
        d.hasStatus = true;
        break;
    case R4P_TOAST:
        d.toast = message->u.toast;
        d.toastUntil = session.ms + (d.toast.dur100ms ? d.toast.dur100ms * 100u : 1500u);
        break;
    case R4P_LIST: d.list = message->u.list; break;
    case R4P_TAPE_WAVE:
        d.wave = message->u.wave;
        if (!d.wave.n) memset(&d.position, 0, sizeof d.position);
        break;
    case R4P_TAPE_POS: d.position = message->u.tpos; break;
    case R4P_METERS: d.meters = message->u.meters; break;
    case R4P_ROLL: d.roll = message->u.roll; break;
    default: break;
    }
}

void onConnection(void*, int connected) {
    if (!connected) resetDisplay();
}

void onListSelection(void*, uint8_t index) { session.display.list.sel = index; }
void onListClosed(void*) { session.display.list.total = 0; }

void push(Action action, unsigned id, int value, bool shift) {
    const unsigned mask = field_irq_lock();
    const unsigned write = input.write;
    if (write - input.read < inputSize) {
        const unsigned event = unsigned(action) | (id << 4) |
                               (static_cast<unsigned>(value) & 255u) << 12 |
                               (unsigned(shift) << 20);
        input.events[write & (inputSize - 1)] = event;
        barrier();
        input.write = write + 1;
    } else {
        ++input.lost;
    }
    field_irq_unlock(mask);
}

unsigned noteIndex(unsigned key) {
    for (unsigned index = 0; index < noteCount; ++index) {
        if (piano[index] == key) return index;
    }
    return noteCount;
}

unsigned panelButton(unsigned key, bool shifted) {
    static const uint8_t groups[][4] = {
        {R4CTL_HOME, R4CTL_ENV, R4CTL_LFO, R4CTL_FX},
        {R4CTL_EDIT, R4CTL_GLO, R4CTL_ARP, R4CTL_SEQ}
    };
    if (key >= 6 && key <= 9) return groups[shifted][key - 6];
    switch (key) {
    case 10: return shifted ? noButton : R4CTL_SAVE;
    case 12: return R4CTL_SEQ;
    case 33: return R4CTL_REC;
    case 34: return R4CTL_PLAY;
    case 36: return R4CTL_OCT_DOWN;
    case 37: return R4CTL_OCT_UP;
    default: return noButton;
    }
}

static uint8_t pressedButtons[65]; // captures each button's group until its physical release

bool sendButton(unsigned id, bool down) {
    const unsigned bit = 1u << id;
    if (((session.buttons & bit) != 0) == down) return true;
    if (!r4ctl_button(&session.controller, static_cast<uint8_t>(id), down)) return false;
    session.buttons ^= bit;
    return true;
}

bool sendNote(unsigned index, unsigned velocity) {
    const unsigned bit = 1u << index;
    const bool down = velocity != 0;
    if (((session.notes & bit) != 0) == down) return true;
    const uint8_t pitch = static_cast<uint8_t>(firstNote + index);
    const bool sent = down ? r4ctl_note_on(&session.controller, midiChannel, pitch, velocity)
                           : r4ctl_note_off(&session.controller, midiChannel, pitch);
    if (sent) session.notes ^= bit;
    return sent;
}

bool releaseAll() {
    for (unsigned i = 0; i < noteCount; ++i) {
        if ((session.notes & (1u << i)) && !sendNote(i, 0)) return false;
    }
    for (unsigned i = 0; i < R4P_NBTN; ++i) {
        if ((session.buttons & (1u << i)) && !sendButton(i, false)) return false;
    }
    return true;
}

void disconnect() {
    receive.enabled = 0;
    barrier();
    receive.read = receive.write;
    r4ctl_set_link(&session.controller, 0);
    session.link = false;
    session.buttons = 0;
    session.notes = 0;
    resetDisplay();
}

void connect() {
    if (session.link) return;
    r4ctl_set_link(&session.controller, 1);
    session.link = true;
    barrier();
    if (++session.rxGeneration == 0) ++session.rxGeneration;
    receive.enabled = session.rxGeneration;
}

void receivePending() {
    for (unsigned count = 0; count < 10 && receive.read != receive.write; ++count) {
        const unsigned read = receive.read;
        barrier();
        const auto& frame = receive.frames[read & (rxSize - 1)];
        if (frame.generation == receive.enabled)
            r4ctl_receive_frame(&session.controller, frame.bytes, frame.length);
        barrier();
        receive.read = read + 1;
    }
}

void openSession() {
    if (session.closing && session.link) {
        // If a close is already queued, discard its old receive frames before a new handshake.
        releaseAll();
        disconnect();
    }
    session.closing = false;
    helpTab = HelpTab::closed;
    session.glowUntil = 0;
    r4ctl_set_mode(&session.controller, R4CTL_CONTROLLER);
    resetDisplay();
}

bool pulse(unsigned id) {
    return sendButton(id, true) && sendButton(id, false);
}

enum StopPhase { stopIdle, stopDown, stopUp };
static StopPhase stopPhase;

bool stopTransport() {
    if (stopPhase == stopIdle) {
        const Display& d = session.display;
        if (!d.list.total && (!d.hasStatus || !(d.status.flags & R4P_ST_PLAY) ||
                             static_cast<int>(session.stopAt - session.ms) > 0)) return true;
        if (d.list.total) return pulse(R4CTL_SAVE);
        if (!sendButton(R4CTL_SEL, false)) return false;
        // RUN4 exposes a play toggle. Use its play state to avoid starting transport from STOP.
        stopPhase = stopDown;
    }
    if (stopPhase == stopDown) {
        if (!sendButton(R4CTL_PLAY, true)) return false;
        stopPhase = stopUp;
    }
    if (!sendButton(R4CTL_PLAY, false)) return false;
    stopPhase = stopIdle;
    session.stopAt = session.ms + 200;
    session.display.status.flags &= ~R4P_ST_PLAY;
    return true;
}

bool applyEvent(unsigned event) {
    const auto kind = static_cast<Action>(event & 15u);
    const unsigned id = (event >> 4) & 255u;
    const int value = static_cast<int8_t>(event >> 12);
    const bool shifted = ((event >> 20) & 1u) != 0;

    if (kind == resync) {
        if (!releaseAll()) return false;
        disconnect();
        stopPhase = stopIdle;
        return true;
    }
    if (!session.link || !r4ctl_connected(&session.controller)) return true;

    if (kind == note) return sendNote(id, static_cast<unsigned>(value));
    if (kind == shiftEdge) return sendButton(R4CTL_SEL, value != 0);
    if (kind == stop) return stopTransport();
    if (kind == select || kind == cancel) {
        if (!session.display.list.total) return true;
        return pulse(kind == select ? R4CTL_HOME : R4CTL_SAVE);
    }

    if (kind == button && !value) return sendButton(id, false);
    if (!sendButton(R4CTL_SEL, shifted)) return false;
    if (kind == button) return sendButton(id, true);
    if (kind == encoder) {
        const unsigned routed = session.display.list.total ? unsigned(R4CTL_SELECT) : id;
        if (!r4ctl_encoder(&session.controller, static_cast<uint8_t>(routed), value)) return false;
        if (id >= R4CTL_KNOB1 && id <= R4CTL_KNOB4) {
            session.glowKnob = static_cast<int>(id - R4CTL_KNOB1);
            session.glowUntil = session.ms + 320;
        }
    }
    return true;
}

void processInput() {
    if (input.lost != session.seenInputLost) {
        if (!releaseAll()) return;
        stopPhase = stopIdle;
        input.read = input.write;
        session.seenInputLost = input.lost;
    }
    for (unsigned count = 0; count < 32 && input.read != input.write; ++count) {
        const unsigned read = input.read;
        barrier();
        if (!applyEvent(input.events[read & (inputSize - 1)])) break;
        barrier();
        input.read = read + 1;
    }
}
} // namespace

unsigned field_rx_generation() { return receive.enabled; }

void field_rx_enqueue(const uint8_t* bytes, unsigned length, unsigned generation) {
    if (generation != receive.enabled) return;
    const unsigned write = receive.write;
    if (write - receive.read >= rxSize) {
        ++receive.lost;
        return;
    }
    IncomingFrame& frame = receive.frames[write & (rxSize - 1)];
    frame.length = length;
    frame.generation = generation;
    memcpy(frame.bytes, bytes, length);
    barrier();
    receive.write = write + 1;
}

extern "C" int run4_field_input(const Op1fInput* e) {
    const unsigned key = e->key;
    const bool down = e->what == OP1F_DOWN || e->what == OP1F_DOWN_SHIFT;
    if (key == 38) {
        if (e->what == OP1F_UP) shiftHeld = 0;
        if (!e->mine) return 0;
        if (down) shiftHeld = 1;
        if (helpTab == HelpTab::closed || !down) push(shiftEdge, 0, down, false);
        return 1;
    }

    const bool shifted = shiftHeld || e->shift || e->what == OP1F_DOWN_SHIFT;
    if (key == 11 && down && shifted) {
        if (e->mine) op1f_page_close(&op1f_card_run4_field);
        else op1f_page_show(&op1f_card_run4_field, nullptr, 0);
        return 1;
    }

    // The base still delivers releases for keys consumed by this card after the page closes.
    if (!e->mine) {
        if (e->what == OP1F_UP && key >= 61 && key <= 64) pressedEncoders &= ~(1u << (key - 61));
        if (e->what == OP1F_UP && key < sizeof pressedButtons) pressedButtons[key] = 0;
        return 0;
    }

    const HelpTab tab = helpTab;
    if (key == 0 && e->what != OP1F_TURN) {
        if (down) helpTab = tab == HelpTab::closed ? HelpTab::start : HelpTab::closed;
        return 1;
    }

    if (tab != HelpTab::closed) {
        if (e->what == OP1F_TURN) {
            if (key == 0) {
                const int next = static_cast<int>(tab) + e->turn / 1024;
                const int last = static_cast<int>(HelpTab::browse);
                helpTab = static_cast<HelpTab>(next < 0 ? 0 : next > last ? last : next);
            }
            return 1;
        }
        if (down) {
            if (key >= 6 && key <= 9) helpTab = static_cast<HelpTab>(key - 6);
            return 1;
        }
        // Releases for notes and controls already held before Help opened
        // still run through their normal paths.
    }

    if (e->what == OP1F_TURN) {
        if (key >= 4) return 0;
        static const uint8_t held[] = {R4CTL_SELECT, R4CTL_ALGORITHM, R4CTL_PRESETS, R4CTL_KNOB4};
        const unsigned id = (pressedEncoders & (1u << key)) ? unsigned(held[key]) : unsigned(R4CTL_KNOB1) + key;
        const int steps = e->turn / 1024;
        int delta = steps > 252 ? 252 : steps < -252 ? -252 : steps;
        while (delta != 0) {
            const int chunk = delta > 63 ? 63 : delta < -63 ? -63 : delta;
            push(encoder, id, chunk, shifted);
            delta -= chunk;
        }
        return 1;
    }

    if (!down && e->what != OP1F_UP) return 0;
    if (key >= 61 && key <= 64) {
        if (down) pressedEncoders |= 1u << (key - 61);
        else pressedEncoders &= ~(1u << (key - 61));
        return 1;
    }

    const unsigned index = noteIndex(key);
    if (index != noteCount) {
        const unsigned velocity = down ? (e->record ? e->record[1] : 100u) : 0u;
        push(note, index, down ? (velocity > 127 ? 127 : velocity ? velocity : 1) : 0, shifted);
        return 1;
    }

    switch (key) {
    case 1: if (down) push(resync, 0, 0, false); return 1;
    case 11: if (down) push(cancel, 0, 0, false); return 1;
    case 35: if (down) push(stop, 0, 0, false); return 1;
    case 54: if (down) push(select, 0, 0, false); return 1;
    case 55: case 56: case 57: return 1;
    case 43: return 1; // avoid input changes under the controller page
    default: break;
    }

    if (key >= sizeof pressedButtons) return 0;
    const unsigned id = down ? panelButton(key, shifted)
                             : pressedButtons[key] ? pressedButtons[key] - 1u : noButton;
    if (id == noButton) return key == 10 || tab != HelpTab::closed;
    pressedButtons[key] = down ? static_cast<uint8_t>(id + 1) : 0;
    push(button, id, down, shifted);
    return 1;
}

extern "C" void run4_field_frame(const Op1fFrame* now) {
    session.ms = now->ms;
    if (!session.initialized) {
        const r4ctl_callbacks_t callbacks = {
            nullptr, sendSysEx, sendMIDI, onMessage, onConnection, onListSelection, onListClosed
        };
        r4ctl_init(&session.controller, &callbacks, 1, 0);
        r4ctl_set_display_profile(&session.controller, R4CTL_DISPLAY_ROLL);
        session.initialized = true;
    }

    const bool visible = now->page == &op1f_card_run4_field && !now->disk;
    const bool ready = !now->disk && field_usb_ready();
    if (visible && !session.visible) openSession();
    if (!visible && session.visible) {
        input.read = input.write;
        stopPhase = stopIdle;
        helpTab = HelpTab::closed;
        session.closing = session.link;
        session.closingSince = now->ms;
    }
    session.visible = visible;

    if (!ready && session.link) {
        disconnect();
        session.closing = false;
    }
    if (visible && ready && !session.link) connect();

    if (session.link) {
        if (receive.lost != session.seenRxLost && visible) {
            session.seenRxLost = receive.lost;
            if (releaseAll()) {
                disconnect();
                connect();
            }
        }
        receivePending();
        r4ctl_poll(&session.controller, now->ms);
    }

    if (session.closing) {
        const bool elapsed = now->ms - session.closingSince >= 1600;
        if (elapsed) {
            disconnect();
            session.closing = false;
        } else if (releaseAll()) {
            r4ctl_set_mode(&session.controller, R4CTL_LOCAL);
            r4ctl_poll(&session.controller, now->ms);
            if (r4ctl_connected(&session.controller)) {
                disconnect();
                session.closing = false;
            }
        }
    }

    if (!visible) return;
    processInput();
    if (!now->canvas) return;
    const int glow = static_cast<int>(session.glowUntil - now->ms) > 0 ? session.glowKnob : -1;
    drawField(now->canvas, session.display, now->ms, ready, r4ctl_connected(&session.controller), helpTab, glow);
}
