/* SPDX-License-Identifier: MIT
 * The loader populates this trampoline with the USB-MIDI parser's displaced
 * instructions and jump back. RUN4's filter calls it with all other packets.
 */
.section .bss
.balign 4
.global run4_usb_stock
.type run4_usb_stock, STT_OBJECT
run4_usb_stock:
    .space 18
.size run4_usb_stock, .-run4_usb_stock
