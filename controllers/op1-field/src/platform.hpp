#pragma once
#include <stddef.h>
#include <stdint.h>

bool field_usb_ready();
bool field_usb_send(const uint8_t packets[][4], size_t count);
unsigned field_irq_lock();
void field_irq_unlock(unsigned mask);
