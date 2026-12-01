// SPDX-License-Identifier: MIT
#include "build_r6e_card.h"
#include "display.hpp"

namespace {
// RUN4 1.9.2, WandaTheme.Color Standard Dark, converted to RGB565.
constexpr unsigned gray(unsigned level) { return OP1F_COLOUR(level, level, level); }
constexpr unsigned background = gray(8);
constexpr unsigned panel = gray(17);
constexpr unsigned raised = gray(27);
constexpr unsigned grid = gray(46);
constexpr unsigned subtle = gray(38);
constexpr unsigned white = gray(240);
constexpr unsigned dim = gray(168);
constexpr unsigned playInk = gray(204);
constexpr unsigned playhead = gray(255);
constexpr unsigned loopMarker = gray(128);
constexpr unsigned barFill = gray(140);
constexpr unsigned barTrack = gray(31);
constexpr unsigned idleInk = gray(77);
constexpr unsigned recordInk = OP1F_COLOUR(242, 36, 36);
constexpr unsigned overdubInk = OP1F_COLOUR(235, 153, 31);
constexpr unsigned syncInk = OP1F_COLOUR(255, 199, 26);
constexpr int tileWidth = 111;

void box(void* c, int x, int y, int w, int h, unsigned colour) {
    if (w > 0 && h > 0) op1f_paint_box(c, x, y, w, h, colour);
}

void label(void* c, int x, int y, const char* text, unsigned colour, int scale = 1) {
    op1f_paint_text(c, x, y, text, colour, scale);
}

void wireLabel(void* c, int x, int y, const char* text, unsigned colour, int scale, unsigned limit) {
    char folded[R4P_STR_MAX + 1];
    r4p_fold_str(folded, text);
    if (limit < sizeof folded) folded[limit] = 0;
    label(c, x, y, folded, colour, scale);
}

char* number(char* out, unsigned value) {
    char reversed[10];
    unsigned count = 0;
    do {
        reversed[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof reversed);
    while (count) *out++ = reversed[--count];
    *out = 0;
    return out;
}

void ratio(char* out, unsigned at, unsigned count) {
    char* end = number(out, at);
    *end++ = '/';
    number(end, count);
}

unsigned wireColour(uint8_t r, uint8_t g, uint8_t b, unsigned fallback) {
    return (r || g || b) ? OP1F_COLOUR(r * 2, g * 2, b * 2) : fallback;
}

unsigned trackColour(const r4p_page_t& page) {
    return wireColour(page.r, page.g, page.b, dim);
}

void header(void* c, const Display& d) {
    box(c, 0, 0, 480, 32, panel);
    box(c, 0, 31, 480, 1, subtle);
    const char* path = d.page.path[0] ? d.page.path : d.page.title;
    wireLabel(c, 13, 9, d.hasPage ? path : "RUN4 FIELD", white, 2, 27);
    box(c, 347, 5, 121, 22, raised);
    box(c, 347, 5, 3, 22, d.hasPage ? trackColour(d.page) : syncInk);
    wireLabel(c, 357, 9, d.hasPage ? d.page.track : "RUN4", white, 2, 9);
}

void transport(void* c, const Display& d, bool ready, bool paired, unsigned ms) {
    box(c, 0, 194, 480, 22, panel);
    box(c, 0, 194, 480, 1, grid);
    if (d.hasStatus) {
        char tempo[12];
        char* at = number(tempo, d.status.bpm10 / 10u);
        *at++ = '.';
        *at++ = static_cast<char>('0' + d.status.bpm10 % 10u);
        *at = 0;
        label(c, 12, 198, tempo, syncInk, 2);
        label(c, 89, 202, "BPM", dim);
        char position[14];
        at = number(position, d.status.bar);
        *at++ = '.';
        number(at, d.status.beat);
        label(c, 123, d.status.bar >= 1000 ? 202 : 198, position, white, d.status.bar >= 1000 ? 1 : 2);
    }

    const bool playing = d.hasStatus && (d.status.flags & R4P_ST_PLAY);
    const bool recording = d.hasStatus && (d.status.flags & R4P_ST_REC);
    const bool overdub = recording && (d.status.flags & R4P_ST_OVERDUB);
    const unsigned activity = overdub ? overdubInk : recording ? recordInk : playing ? playInk : idleInk;
    box(c, 211, 202, 6, 6, activity);
    label(c, 221, 202, overdub ? "DUB" : recording ? "REC" : playing ? "PLAY" : "STOP",
          recording || playing ? activity : dim);
    if (d.toast.text[0] && static_cast<int>(d.toastUntil - ms) > 0) {
        wireLabel(c, 277, 202, d.toast.text, white, 1, 24);
    } else {
        label(c, 277, 202, paired ? "USB" : ready ? "PAIRING" : "OFFLINE", ready && !paired ? syncInk : dim);
        label(c, 370, 202, "HELP", dim);
        label(c, 408, 202, "SHIFT+DROP", dim);
    }
}

void meter(void* c, const Display& d, int x, int y) {
    for (unsigned i = 0; i < R4P_NMETERS; ++i) {
        const int xx = x + static_cast<int>(i) * 11;
        const int height = (d.meters.level[i] * 44) >> 7;
        box(c, xx, y, 7, 45, grid);
        box(c, xx, y + 45 - height, 7, height, d.meters.clip & (1u << i) ? recordInk : playInk);
        if (d.meters.clip & (1u << i)) box(c, xx, y - 3, 7, 2, recordInk);
        char name[2] = {i == 4 ? 'M' : static_cast<char>('1' + i), 0};
        label(c, xx, y + 48, name, dim);
    }
}

void waveform(void* c, const Display& d) {
    wireLabel(c, 14, 40, d.wave.label, dim, 1, 24);
    label(c, 410, 40, "LEVEL", dim);
    constexpr int start = 15, width = 383, baseline = 83;
    box(c, start, baseline, width, 1, grid);
    const unsigned count = d.wave.n;
    unsigned xRemainder = 0;
    int x = start;
    const int loopIn = start + ((d.position.in * width) >> 14);
    const int loopOut = start + ((d.position.out * width) >> 14);
    const bool loop = !(d.position.flags & R4P_TP_NOLOOP) && loopOut > loopIn;
    for (unsigned i = 0; i < count; ++i) {
        xRemainder += width;
        const int before = x;
        while (xRemainder >= count) { xRemainder -= count; ++x; }
        const int h = 1 + ((d.wave.peak[i] * 28) >> 7);
        const bool inLoop = !loop || (before >= loopIn && before < loopOut);
        box(c, before, baseline - h, x - before - 1, h * 2, inLoop ? playInk : grid);
    }
    if (loop) {
        box(c, loopIn, 116, loopOut - loopIn, 2, loopMarker);
        box(c, loopIn, 108, 2, 10, loopMarker);
        box(c, loopOut - 1, 108, 2, 10, loopMarker);
    }
    const int play = start + ((d.position.play * width) >> 14);
    box(c, play, 52, 2, 64, playhead);
    meter(c, d, 410, 56);
}

void pianoRoll(void* c, const r4p_roll_t& roll, unsigned accent) {
    wireLabel(c, 14, 40, roll.label, dim, 1, 24);
    label(c, 305, 40, "PIANO ROLL", dim);
    char window[20];
    ratio(window, roll.first + 1u, roll.total);
    label(c, 411, 40, window, dim);
    if (!roll.rows || !roll.steps) return;

    constexpr unsigned width = 426;
    constexpr int x0 = 36, baseline = 125;
    unsigned columns[R4P_ROLL_STEPS + 1];
    unsigned rem = 0, pos = x0;
    columns[0] = pos;
    for (unsigned i = 0; i < roll.steps; ++i) {
        rem += width;
        while (rem >= roll.steps) { rem -= roll.steps; ++pos; }
        columns[i + 1] = pos;
    }

    const int rowHeight = roll.rows <= 8 ? 8 : roll.rows <= 12 ? 6 : roll.rows <= 16 ? 4 : 3;
    const int top = baseline - roll.rows * rowHeight;
    for (unsigned row = 0; row < roll.rows; ++row) {
        const int y = baseline - (row + 1) * rowHeight;
        const unsigned pitchClass = (roll.lo + row) % 12u;
        const bool sharp = pitchClass == 1 || pitchClass == 3 || pitchClass == 6 ||
                           pitchClass == 8 || pitchClass == 10;
        box(c, 14, y, sharp ? 13 : 19, rowHeight - 1, sharp ? grid : dim);
        box(c, x0, y, width, 1, pitchClass == 0 ? grid : panel);
    }
    unsigned beat = 0;
    for (unsigned i = 0; i <= roll.steps; ++i) {
        box(c, columns[i], top, 1, baseline - top, beat == 0 ? grid : panel);
        if (++beat >= roll.beat) beat = 0;
    }
    for (unsigned i = 0; i < roll.n; ++i) {
        const auto& n = roll.note[i];
        const int xx = columns[n.col] + 1;
        const int y = baseline - (n.row + 1) * rowHeight;
        const unsigned colour = n.flags & R4P_RN_MUTED ? grid : n.flags & R4P_RN_SEL ? white : accent;
        box(c, xx, y, columns[n.col + n.len] - xx, rowHeight - 1, colour);
    }
    if (roll.play < roll.steps) box(c, columns[roll.play], top, 2, baseline - top, playhead);
    if (roll.cur_col < roll.steps && roll.cur_row < roll.rows) {
        const int xx = columns[roll.cur_col];
        const int y = baseline - (roll.cur_row + 1) * rowHeight;
        const int w = columns[roll.cur_col + 1] - xx;
        box(c, xx, y, w, 1, white);
        box(c, xx, y + rowHeight - 1, w, 1, white);
    }
}

void valueBar(void* c, int x, int y, int width, const r4p_slot_t& slot, unsigned accent) {
    box(c, x, y, width, 4, barTrack);
    if (slot.kind == R4P_KIND_UNI) {
        box(c, x, y, (slot.value * (width + 1)) >> 14, 4, accent);
    } else if (slot.kind == R4P_KIND_BI) {
        const int amount = slot.value * width >> 14;
        const int middle = width / 2;
        if (amount < middle) box(c, x + amount, y, middle - amount, 4, accent);
        else box(c, x + middle, y, amount - middle, 4, accent);
        box(c, x + middle, y - 1, 1, 6, white);
    } else if (slot.kind == R4P_KIND_TOGGLE && slot.value != 0) {
        box(c, x, y, width, 4, accent);
    }
}

void tiles(void* c, const Display& d, int highlightedKnob, bool compact) {
    const int top = compact ? 131 : 73;
    const int height = compact ? 55 : 87;
    for (unsigned i = 0; i < R4P_NSLOTS; ++i) {
        const int x = 12 + static_cast<int>(i) * 115;
        const auto& slot = d.page.slot[i];
        const bool focused = d.page.cursor == i || static_cast<int>(i) == highlightedKnob;
        const unsigned accent = focused ? trackColour(d.page) : barFill;
        box(c, x, top, tileWidth, height, focused ? raised : panel);
        box(c, x, top, tileWidth, focused ? 2 : 1, focused ? accent : subtle);
        const char knob[] = {'K', static_cast<char>('1' + i), 0};
        label(c, x + 7, top + 7, knob, dim);
        wireLabel(c, x + 25, top + 7, slot.name, focused ? white : dim, 1, 13);
        unsigned length = 0;
        while (length < 6 && slot.text[length]) ++length;
        const int scale = compact || length > 5 ? 2 : 3;
        wireLabel(c, x + 7, top + (compact ? 23 : 31), slot.text, white, scale, scale == 3 ? 5 : 8);
        valueBar(c, x + 7, top + height - 10, 97, slot, accent);
    }
}

void overview(void* c, const Display& d) {
    wireLabel(c, 12, 42, d.page.title, white, 2, 24);
    if (d.page.item_count) {
        char focus[24];
        ratio(focus, d.page.item_idx + 1u, d.page.item_count);
        label(c, 408, 47, focus, dim);
    }
    static const char* const groups[] = {"T1 HOME", "T2 ENV", "T3 LFO", "T4 FX"};
    static const uint8_t ids[] = {6, 2, 3, 0}; // RUN4 HOME, ENV, LFO, FX
    for (unsigned i = 0; i < 4; ++i) {
        const int x = 12 + static_cast<int>(i) * 115;
        const bool active = d.leds.btn[ids[i]] >= R4P_LED_ON;
        if (active) box(c, x, 185, 17, 1, trackColour(d.page));
        label(c, x, 173, groups[i], active ? white : dim);
    }
}

void largeValue(void* c, const Display& d) {
    const auto& slot = d.page.slot[d.valueSlot];
    const unsigned accent = trackColour(d.page);
    box(c, 139, 42, 202, 79, raised);
    box(c, 139, 42, 202, 2, accent);
    box(c, 139, 119, 202, 2, accent);
    wireLabel(c, 150, 51, slot.name, dim, 1, 24);
    wireLabel(c, 150, 66, slot.text, white, 3, 10);
    valueBar(c, 150, 104, 180, slot, accent);
}

void list(void* c, const r4p_list_t& data, unsigned accent) {
    wireLabel(c, 13, 40, data.title, white, 2, 24);
    char count[12];
    ratio(count, data.sel + 1u, data.total);
    label(c, 411, 46, count, dim);
    for (unsigned i = 0; i < data.n; ++i) {
        const int y = 61 + static_cast<int>(i) * 18;
        const bool selected = data.sel == data.first + i;
        box(c, 12, y, 456, 16, selected ? raised : panel);
        if (selected) box(c, 12, y, 3, 16, accent);
        wireLabel(c, 23, y + 4, data.item[i], selected ? white : dim, 1, R4P_STR_MAX);
    }
    label(c, 12, 202, "TURN TO BROWSE   BLUE CLICK TO CHOOSE   DROP TO CANCEL", dim);
}

struct HelpCard {
    const char* gesture;
    const char* title;
    const char* detail;
};

struct HelpSheet {
    const char* tab;
    const char* heading;
    HelpCard cards[4];
};

constexpr HelpSheet helpSheets[] = {
    {"START", "Start controlling RUN4", {
        {"SHIFT + DROP", "Open / exit RUN4", "Switch between RUN4 and Field."},
        {"K1-K4 TURN", "Edit parameters", "Each knob matches its tile."},
        {"SHIFT + TURN", "Fine adjustment", "Use smaller steps."},
        {"METRONOME", "Reconnect USB", "Pair with the app again."},
    }},
    {"PAGES", "Find a parameter", {
        {"T1-T4", "Main pages", "HOME / ENV / LFO / FX"},
        {"SHIFT + T1-T4", "More pages", "EDIT / GLO / ARP / SEQ (SPLIT)"},
        {"BLUE / GREY PRESS + TURN", "Focus / subpage", "Blue moves focus, grey pages."},
        {"OCHRE PRESS + TURN", "Switch track", "Hold the knob while turning it."},
    }},
    {"PLAY", "Play and record", {
        {"PLAY / STOP", "Start / stop", "Controls the current RUN4 view."},
        {"REC / SHIFT + REC", "Record / overdub", "On views that offer recording."},
        {"OCT -/+ / SHIFT + OCT", "Octave / track", "Add Shift to change tracks."},
        {"LIFT", "Undo", "Undo the last RUN4 change."},
    }},
    {"BROWSE", "Workspaces and lists", {
        {"T1 DOUBLE PRESS", "Workspaces", "Choose a RUN4 workspace."},
        {"T2-T4 DOUBLE PRESS", "Parameter list", "Browse the selected page group."},
        {"TURN / BLUE CLICK", "Browse & select", "Turn to move. Click blue to pick."},
        {"DROP", "Close a list", "Return to the parameter view."},
    }},
};

void helpCard(void* c, const HelpCard& card, int x, int y, unsigned accent) {
    box(c, x, y, 222, 54, panel);
    box(c, x, y, 2, 54, accent);
    int chars = 0;
    while (card.gesture[chars]) ++chars;
    box(c, x + 10, y + 5, chars * 6 + 10, 14, raised);
    label(c, x + 15, y + 9, card.gesture, white);
    label(c, x + 10, y + 23, card.title, white, 2);
    label(c, x + 10, y + 42, card.detail, dim);
}

void helpPage(void* c, HelpTab tab, unsigned accent) {
    const unsigned current = static_cast<unsigned>(tab);
    constexpr unsigned tabCount = sizeof helpSheets / sizeof *helpSheets;
    static_assert(tabCount == static_cast<unsigned>(HelpTab::closed), "One sheet per help tab");

    label(c, 12, 8, "RUN4 HELP", white, 2);
    label(c, 398, 12, "HELP: CLOSE", dim);
    for (unsigned i = 0; i < tabCount; ++i) {
        const int x = 12 + static_cast<int>(i) * 115;
        const bool active = i == current;
        const char key[] = {'T', static_cast<char>('1' + i), 0};
        box(c, x, 30, 111, 21, active ? raised : panel);
        box(c, x + 6, 34, 20, 13, grid);
        label(c, x + 10, 37, key, white);
        label(c, x + 33, 37, helpSheets[i].tab, active ? white : dim);
        if (active) box(c, x, 49, 111, 2, accent);
        box(c, 418 + static_cast<int>(i) * 13, 207, 9, 3, active ? accent : grid);
    }

    const HelpSheet& sheet = helpSheets[current];
    label(c, 12, 60, sheet.heading, white, 2);
    for (unsigned i = 0; i < 4; ++i) {
        helpCard(c, sheet.cards[i], i & 1 ? 246 : 12, i < 2 ? 80 : 140, accent);
    }
    label(c, 12, 203, "BLUE TURN / T1-T4: SWITCH TAB", dim);
}
} // namespace

void drawField(void* c, const Display& d, unsigned ms, bool ready, bool paired,
               HelpTab helpTab, int highlightedKnob) {
    box(c, 0, 0, 480, 216, background);
    const unsigned accent = trackColour(d.page);
    if (helpTab != HelpTab::closed) { helpPage(c, helpTab, accent); return; }
    header(c, d);
    if (d.list.total) {
        list(c, d.list, wireColour(d.list.r, d.list.g, d.list.b, accent));
        return;
    }
    if (!d.hasPage) {
        label(c, 13, 74, ready ? (paired ? "WAITING FOR PAGE" : "WAITING FOR RUN4") : "CONNECT USB MIDI", white, 3);
        label(c, 13, 106, ready ? "OPEN RUN4 ON YOUR IPHONE OR IPAD" : "CONNECT FIELD TO YOUR IPHONE OR IPAD", dim);
    } else {
        const bool compact = d.roll.rows || d.wave.n;
        if (d.roll.rows) pianoRoll(c, d.roll, accent);
        else if (d.wave.n) waveform(c, d);
        else overview(c, d);
        tiles(c, d, highlightedKnob, compact);
        if (d.valueSlot < R4P_NSLOTS && static_cast<int>(d.valueUntil - ms) > 0) largeValue(c, d);
    }
    transport(c, d, ready, paired, ms);
}
