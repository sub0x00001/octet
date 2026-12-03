/* Which interface of a USB device octet reads, from its configuration
 * descriptor alone (no device needed, so it runs in the tests too). */
#ifndef OCTET_USBDESC_H
#define OCTET_USBDESC_H

#include <stddef.h>
#include <stdint.h>

#define VID_8BITDO 0x2DC8

enum {
    USBPAD_NONE = 0,
    USBPAD_8BITDO,      /* 8BitDo DInput: HID report 1 (map8bitdo.c) */
    USBPAD_XINPUT,      /* Xbox 360 protocol, vendor interface ff/5d/01 (mapxinput.c) */
    USBPAD_SWITCH,      /* Nintendo Switch Pro Controller, 057e:2009 (mapswitch.c) */
    USBPAD_XINPUT_WIRELESS, /* Xbox 360 Wireless Receiver, vendor interface ff/5d/81: its first
                               controller (mapxinput.c) */
};

typedef struct {
    int kind;
    uint8_t iface;
    uint8_t ep_in, ep_out;          /* ep_out 0: none */
    uint16_t mps_in, mps_out;
    uint32_t hide;                  /* bit n: interface n is a boot keyboard or mouse beside the pad
                                       (the USB Wireless Adapter 2's macros), hidden from the console */
} usbdesc_pick;

/* Picks the interface to read:
 *   1. an XInput interface (class ff, subclass 5d, protocol 01), any vendor;
 *   2. an Xbox 360 Wireless Receiver's first controller (ff/5d/81), any vendor:
 *      the receiver has one such interface per controller, up to four;
 *   3. a Switch Pro Controller (057e:2009): its HID interface;
 *   4. on an 8BitDo, the first HID interface that is not a boot keyboard or
 *      mouse (the 8BitDo 310a receiver also has a keyboard interface).
 * Each needs an interrupt IN endpoint. Returns the kind, USBPAD_NONE if none. */
int usbdesc_choose(const unsigned char *cfg, int len, uint16_t vid, uint16_t pid, usbdesc_pick *out);

/* Every controller of an Xbox 360 Wireless Receiver (ff/5d/81 interfaces with
 * an interrupt IN endpoint), in descriptor order: the receiver's controllers
 * 1 to 4. Returns how many, 0 if it is not a receiver. */
#define USBDESC_X360W_MAX 4
int usbdesc_x360w(const unsigned char *cfg, int len, usbdesc_pick out[USBDESC_X360W_MAX]);

/* A string descriptor (UTF-16LE) as ASCII, '?' for anything else, trailing
 * spaces dropped, cut to fit `size`. 0 if it is not one or is blank. */
int usbdesc_string(const unsigned char *d, int len, char *out, size_t size);

/* The product's name, where its own is not: the 8BitDo USB Wireless Adapter 2
 * calls itself "8BitDo Receiver" or "Controller", clones of the Xbox 360
 * Wireless Receiver have no name at all. NULL if none is known. */
const char *usbdesc_known_name(uint16_t vid, uint16_t pid, const char *manufacturer);

#endif
