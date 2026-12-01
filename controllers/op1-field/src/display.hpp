// SPDX-License-Identifier: MIT
#pragma once
#include "../vendor/r4p.h"

struct Display {
    r4p_page_t page;
    r4p_list_t list;
    r4p_wave_t wave;
    r4p_tpos_t position;
    r4p_meters_t meters;
    r4p_roll_t roll;
    r4p_status_t status;
    r4p_leds_t leds;
    r4p_toast_t toast;
    unsigned toastUntil, valueUntil;
    unsigned valueSlot;
    bool hasPage;
    bool hasStatus;
};

enum class HelpTab : unsigned { start, pages, play, browse, closed };

void drawField(void* canvas, const Display& data, unsigned ms, bool ready, bool paired,
               HelpTab helpTab, int highlightedKnob);
