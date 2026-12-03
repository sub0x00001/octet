/* Interface choice and the XInput mapping. Runs on the PC.
 *
 * The 310a descriptor is the one in issue #2 (pad2c-probe on firmware 13.00):
 * the Ultimate 2C receiver in XInput mode. pad2c 0.2.1 read its keyboard. */
#include "usbdesc.h"
#include "usbpad.h"

#include <stdio.h>
#include <string.h>

static int fails;

#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)

/* configuration, interface, HID, endpoint descriptors */
#define CFG(total, n)   9, 0x02, (total) & 0xFF, (total) >> 8, n, 1, 0, 0xA0, 0xFA
#define IFACE(i, n, c, s, p) 9, 0x04, i, 0, n, c, s, p, 0
#define HID             9, 0x21, 0x11, 0x01, 0, 1, 0x22, 0x40, 0
#define EP(a, mps, iv)  7, 0x05, a, 0x03, (mps) & 0xFF, (mps) >> 8, iv

static const unsigned char desc_310a[] = {
    CFG(9 + 9 + 7 + 7 + 9 + 9 + 7 + 9 + 9 + 7 + 7, 3),
    IFACE(0, 2, 0xFF, 0x5D, 0x01), EP(0x84, 32, 1), EP(0x05, 32, 1),
    IFACE(1, 1, 0x03, 0x01, 0x01), HID, EP(0x82, 16, 8),
    IFACE(2, 2, 0x03, 0x00, 0x00), HID, EP(0x83, 64, 1), EP(0x06, 64, 1),
};

/* The receiver as 0.2.1 reads it: one HID interface. */
static const unsigned char desc_hid[] = {
    CFG(9 + 9 + 9 + 7 + 7, 1),
    IFACE(0, 2, 0x03, 0x00, 0x00), HID, EP(0x84, 64, 1), EP(0x03, 64, 1),
};

/* A boot keyboard and nothing else. */
static const unsigned char desc_kbd[] = {
    CFG(9 + 9 + 9 + 7, 1),
    IFACE(0, 1, 0x03, 0x01, 0x01), HID, EP(0x81, 8, 8),
};

/* The Xbox 360 Wireless Receiver (045e:02a9, a clone), from octet-probe on
 * firmware 13.60 in issue #10: four controllers, each an ff/5d/81 interface
 * (input) and an ff/5d/82 one (headset). */
static const unsigned char desc_360w[] = {
    0x09, 0x02, 0x41, 0x01, 0x08, 0x01, 0x00, 0x80, 0x82, 0x09, 0x04, 0x00, 0x00, 0x02, 0xff, 0x5d,
    0x81, 0x00, 0x14, 0x22, 0x00, 0x01, 0x13, 0x81, 0x1d, 0x00, 0x1c, 0x01, 0x02, 0x08, 0x13, 0x01,
    0x0c, 0x00, 0x0c, 0x01, 0x02, 0x08, 0x07, 0x05, 0x81, 0x03, 0x20, 0x00, 0x01, 0x07, 0x05, 0x01,
    0x03, 0x20, 0x00, 0x08, 0x09, 0x04, 0x01, 0x00, 0x02, 0xff, 0x5d, 0x82, 0x00, 0x0c, 0x22, 0x00,
    0x01, 0x01, 0x82, 0x40, 0x00, 0x01, 0x02, 0x20, 0x00, 0x07, 0x05, 0x82, 0x03, 0x20, 0x00, 0x02,
    0x07, 0x05, 0x02, 0x03, 0x20, 0x00, 0x04, 0x09, 0x04, 0x02, 0x00, 0x02, 0xff, 0x5d, 0x81, 0x00,
    0x14, 0x22, 0x00, 0x01, 0x13, 0x83, 0x1d, 0x00, 0x1c, 0x01, 0x02, 0x08, 0x13, 0x03, 0x0c, 0x00,
    0x0c, 0x01, 0x02, 0x08, 0x07, 0x05, 0x83, 0x03, 0x20, 0x00, 0x01, 0x07, 0x05, 0x03, 0x03, 0x20,
    0x00, 0x08, 0x09, 0x04, 0x03, 0x00, 0x02, 0xff, 0x5d, 0x82, 0x00, 0x0c, 0x22, 0x00, 0x01, 0x01,
    0x84, 0x40, 0x00, 0x01, 0x04, 0x20, 0x00, 0x07, 0x05, 0x84, 0x03, 0x20, 0x00, 0x02, 0x07, 0x05,
    0x04, 0x03, 0x20, 0x00, 0x04, 0x09, 0x04, 0x04, 0x00, 0x02, 0xff, 0x5d, 0x81, 0x00, 0x14, 0x22,
    0x00, 0x01, 0x13, 0x85, 0x1d, 0x00, 0x1c, 0x01, 0x02, 0x08, 0x13, 0x05, 0x0c, 0x00, 0x0c, 0x01,
    0x02, 0x08, 0x07, 0x05, 0x85, 0x03, 0x20, 0x00, 0x01, 0x07, 0x05, 0x05, 0x03, 0x20, 0x00, 0x08,
    0x09, 0x04, 0x05, 0x00, 0x02, 0xff, 0x5d, 0x82, 0x00, 0x0c, 0x22, 0x00, 0x01, 0x01, 0x86, 0x40,
    0x00, 0x01, 0x06, 0x20, 0x00, 0x07, 0x05, 0x86, 0x03, 0x20, 0x00, 0x02, 0x07, 0x05, 0x06, 0x03,
    0x20, 0x00, 0x04, 0x09, 0x04, 0x06, 0x00, 0x02, 0xff, 0x5d, 0x81, 0x00, 0x14, 0x22, 0x00, 0x01,
    0x13, 0x87, 0x1d, 0x00, 0x1c, 0x01, 0x02, 0x08, 0x13, 0x07, 0x0c, 0x00, 0x0c, 0x01, 0x02, 0x08,
    0x07, 0x05, 0x87, 0x03, 0x20, 0x00, 0x01, 0x07, 0x05, 0x07, 0x03, 0x20, 0x00, 0x08, 0x09, 0x04,
    0x07, 0x00, 0x02, 0xff, 0x5d, 0x82, 0x00, 0x0c, 0x22, 0x00, 0x01, 0x01, 0x88, 0x40, 0x00, 0x01,
    0x08, 0x20, 0x00, 0x07, 0x05, 0x88, 0x03, 0x20, 0x00, 0x02, 0x07, 0x05, 0x08, 0x03, 0x20, 0x00,
    0x04,
};

static void test_choose(void)
{
    usbdesc_pick p;

    /* the receiver: its first controller, interface 0 */
    CHECK(usbdesc_choose(desc_360w, sizeof desc_360w, 0x045E, 0x02A9, &p) == USBPAD_XINPUT_WIRELESS,
          "360 receiver: not XInput wireless");
    CHECK(p.iface == 0 && p.ep_in == 0x81 && p.mps_in == 32, "360 receiver: in %#x/%u iface %u", p.ep_in, p.mps_in,
          p.iface);
    CHECK(p.ep_out == 0x01 && p.mps_out == 32, "360 receiver: out %#x/%u", p.ep_out, p.mps_out);
    CHECK(p.hide == 0, "360 receiver: hide %#x", (unsigned)p.hide);

    /* all four of its controllers, in order */
    {
        usbdesc_pick w[USBDESC_X360W_MAX];
        static const uint8_t in[] = { 0x81, 0x83, 0x85, 0x87 }, out[] = { 0x01, 0x03, 0x05, 0x07 };
        int k, n = usbdesc_x360w(desc_360w, sizeof desc_360w, w);
        CHECK(n == 4, "360 receiver: %d controllers, want 4", n);
        for (k = 0; k < n && k < 4; k++)
            CHECK(w[k].iface == 2 * k && w[k].ep_in == in[k] && w[k].ep_out == out[k] && w[k].mps_in == 32 &&
                      w[k].mps_out == 32 && w[k].kind == USBPAD_XINPUT_WIRELESS,
                  "360 receiver controller %d: iface %u in %#x out %#x", k, w[k].iface, w[k].ep_in, w[k].ep_out);
        CHECK(usbdesc_x360w(desc_310a, sizeof desc_310a, w) == 0, "wired XInput taken as a receiver");
        CHECK(usbdesc_x360w(desc_360w, 60, w) == 1, "truncated receiver: %d", usbdesc_x360w(desc_360w, 60, w));
    }

    CHECK(usbdesc_choose(desc_310a, sizeof desc_310a, VID_8BITDO, 0, &p) == USBPAD_XINPUT, "310a: not XInput");
    CHECK(p.iface == 0 && p.ep_in == 0x84 && p.mps_in == 32, "310a: in %#x/%u iface %u", p.ep_in, p.mps_in, p.iface);
    CHECK(p.ep_out == 0x05 && p.mps_out == 32, "310a: out %#x/%u", p.ep_out, p.mps_out);

    CHECK(usbdesc_choose(desc_310a, sizeof desc_310a, 0x045E, 0, &p) == USBPAD_XINPUT, "XInput of another vendor");

    CHECK(usbdesc_choose(desc_hid, sizeof desc_hid, VID_8BITDO, 0, &p) == USBPAD_8BITDO, "8BitDo HID: not chosen");
    CHECK(p.ep_in == 0x84 && p.mps_in == 64, "8BitDo HID: in %#x/%u", p.ep_in, p.mps_in);
    CHECK(usbdesc_choose(desc_hid, sizeof desc_hid, 0x1234, 0, &p) == USBPAD_NONE, "HID of another vendor taken");

    CHECK(usbdesc_choose(desc_kbd, sizeof desc_kbd, VID_8BITDO, 0, &p) == USBPAD_NONE, "boot keyboard taken");
    CHECK(usbdesc_choose(desc_310a, 20, VID_8BITDO, 0, &p) == USBPAD_NONE, "truncated descriptor taken");

    /* the boot keyboard beside the pad is to be hidden from the console */
    usbdesc_choose(desc_310a, sizeof desc_310a, VID_8BITDO, 0, &p);
    CHECK(p.hide == (1u << 1), "310a: hide %#x, want interface 1", (unsigned)p.hide);
    usbdesc_choose(desc_hid, sizeof desc_hid, VID_8BITDO, 0, &p);
    CHECK(p.hide == 0, "301c: hide %#x", (unsigned)p.hide);
}

static void test_names(void)
{
    const char *n;

    n = usbdesc_known_name(0x2DC8, 0x3105, "8BitDo");
    CHECK(n && !strcmp(n, "8BitDo USB Wireless Adapter 2"), "3105: %s", n ? n : "(none)");
    n = usbdesc_known_name(0x2DC8, 0x3106, "8BitDo");
    CHECK(n && !strcmp(n, "8BitDo USB Wireless Adapter 2"), "3106: %s", n ? n : "(none)");
    n = usbdesc_known_name(0x045E, 0x028E, "8BitDo");
    CHECK(n && !strcmp(n, "8BitDo USB Wireless Adapter 2"), "028e from 8BitDo: %s", n ? n : "(none)");
    CHECK(!usbdesc_known_name(0x045E, 0x028E, "Microsoft"), "a real Xbox 360 pad renamed");
    CHECK(!usbdesc_known_name(0x2DC8, 0x301C, "8BitDo"), "the 2C dongle renamed");
    n = usbdesc_known_name(0x045E, 0x02A9, "");
    CHECK(n && !strcmp(n, "Xbox 360 Wireless Receiver"), "02a9: %s", n ? n : "(none)");
    n = usbdesc_known_name(0x045E, 0x0719, "Microsoft");
    CHECK(n && !strcmp(n, "Xbox 360 Wireless Receiver"), "0719: %s", n ? n : "(none)");
}

/* Xbox 360 report: 00 14, buttons, LT, RT, LX, LY, RX, RY (int16, y up) */
static void xreport(unsigned char r[20], unsigned b, int lt, int rt, int lx, int ly, int rx, int ry)
{
    int i;
    for (i = 0; i < 20; i++) r[i] = 0;
    r[0] = 0x00;
    r[1] = 0x14;
    r[2] = (unsigned char)b;
    r[3] = (unsigned char)(b >> 8);
    r[4] = (unsigned char)lt;
    r[5] = (unsigned char)rt;
    r[6] = (unsigned char)lx; r[7] = (unsigned char)(lx >> 8);
    r[8] = (unsigned char)ly; r[9] = (unsigned char)(ly >> 8);
    r[10] = (unsigned char)rx; r[11] = (unsigned char)(rx >> 8);
    r[12] = (unsigned char)ry; r[13] = (unsigned char)(ry >> 8);
}

static void xexpect(const char *what, unsigned b, uint32_t want)
{
    unsigned char r[20];
    pad_state st;

    xreport(r, b, 0, 0, 0, 0, 0, 0);
    if (!usbpad_parse_xinput(r, 20, &st)) {
        printf("FAIL %s: not parsed\n", what);
        fails++;
    } else if (st.buttons != want) {
        printf("FAIL %s: buttons %#x, want %#x\n", what, (unsigned)st.buttons, (unsigned)want);
        fails++;
    }
}

static void test_xinput(void)
{
    unsigned char r[20];
    pad_state st;

    xexpect("idle", 0, 0);
    xexpect("up", 0x0001, PAD_UP);
    xexpect("down", 0x0002, PAD_DOWN);
    xexpect("left", 0x0004, PAD_LEFT);
    xexpect("right", 0x0008, PAD_RIGHT);
    xexpect("Start", 0x0010, PAD_OPTIONS);
    xexpect("Back", 0x0020, PAD_CREATE);
    xexpect("L3", 0x0040, PAD_L3);
    xexpect("R3", 0x0080, PAD_R3);
    xexpect("LB", 0x0100, PAD_L1);
    xexpect("RB", 0x0200, PAD_R1);
    xexpect("Guide", 0x0400, PAD_PS);
    xexpect("A", 0x1000, PAD_CROSS);
    xexpect("B", 0x2000, PAD_CIRCLE);
    xexpect("X", 0x4000, PAD_SQUARE);
    xexpect("Y", 0x8000, PAD_TRIANGLE);

    xreport(r, 0, 0, 0, 0, 0, 0, 0);
    usbpad_parse_xinput(r, 20, &st);
    CHECK(st.lx == 128 && st.ly == 127 && st.rx == 128 && st.ry == 127, "centre %u %u %u %u", st.lx, st.ly, st.rx, st.ry);

    xreport(r, 0, 255, 30, -32768, 32767, 32767, -32768);
    usbpad_parse_xinput(r, 20, &st);
    CHECK(st.lx == 0 && st.ly == 0, "left stick up-left: %u %u", st.lx, st.ly);
    CHECK(st.rx == 255 && st.ry == 255, "right stick down-right: %u %u", st.rx, st.ry);
    CHECK(st.l2 == 255 && st.r2 == 30, "triggers %u %u", st.l2, st.r2);
    CHECK((st.buttons & (PAD_L2 | PAD_R2)) == (PAD_L2 | PAD_R2), "trigger buttons %#x", (unsigned)st.buttons);

    xreport(r, 0, 20, 0, 0, 0, 0, 0);
    usbpad_parse_xinput(r, 20, &st);
    CHECK(!(st.buttons & PAD_L2), "light LT pressed L2");

    r[0] = 0x01; r[1] = 0x03;           /* LED status, not input */
    CHECK(!usbpad_parse_xinput(r, 3, &st), "LED status taken as input");
    xreport(r, 0, 0, 0, 0, 0, 0, 0);
    CHECK(!usbpad_parse_xinput(r, 13, &st), "short report taken");
}

/* Packets of the Xbox 360 Wireless Receiver, as in issue #10's probe log
 * (29 bytes each, zero-filled). */
static void wpacket(unsigned char r[29], const unsigned char *head, int n)
{
    int i;
    for (i = 0; i < 29; i++) r[i] = i < n ? head[i] : 0;
}

static void test_xinput_wireless(void)
{
    static const unsigned char joined[] = { 0x08, 0x80 };
    static const unsigned char left[] = { 0x08, 0x00 };
    static const unsigned char announce[] = { 0x00, 0x0f, 0x00, 0xf0, 0xf0, 0xcc, 0x0e, 0xef, 0x3f, 0x30 };
    static const unsigned char status[] = { 0x00, 0x00, 0x00, 0x13, 0xe6 };
    /* the Racing Wheel, steering a little left of centre */
    static const unsigned char wheel[] = { 0x00, 0x01, 0x00, 0xf0, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0xf5, 0xfe };
    unsigned char r[29];
    pad_state st;

    wpacket(r, joined, sizeof joined);
    CHECK(usbpad_parse_xinput_wireless(r, 2, &st) == XW_JOINED, "08 80: not a controller joining");
    wpacket(r, left, sizeof left);
    CHECK(usbpad_parse_xinput_wireless(r, 2, &st) == XW_LEFT, "08 00: not a controller leaving");
    wpacket(r, announce, sizeof announce);
    CHECK(usbpad_parse_xinput_wireless(r, 29, &st) == XW_NONE, "announce taken");
    wpacket(r, status, sizeof status);
    CHECK(usbpad_parse_xinput_wireless(r, 29, &st) == XW_NONE, "status taken");

    wpacket(r, wheel, sizeof wheel);
    CHECK(usbpad_parse_xinput_wireless(r, 29, &st) == XW_INPUT, "wheel report not parsed");
    CHECK(st.buttons == 0 && st.l2 == 0 && st.r2 == 0, "wheel idle: buttons %#x L2 %u R2 %u", (unsigned)st.buttons,
          st.l2, st.r2);
    CHECK(st.lx == 126 && st.ly == 127, "wheel steering: lx %u ly %u", st.lx, st.ly);

    /* the same report as a wired pad's, 4 bytes on: buttons, LT, RT, sticks */
    wpacket(r, wheel, 6);
    r[6] = 0x00; r[7] = 0x10;           /* A */
    r[8] = 200;                         /* LT: brake */
    r[9] = 255;                         /* RT: gas */
    r[10] = 0xff; r[11] = 0x7f;         /* LX: full right */
    CHECK(usbpad_parse_xinput_wireless(r, 29, &st) == XW_INPUT, "pad report not parsed");
    CHECK(st.buttons == (PAD_CROSS | PAD_L2 | PAD_R2), "pad buttons %#x", (unsigned)st.buttons);
    CHECK(st.l2 == 200 && st.r2 == 255 && st.lx == 255, "pad L2 %u R2 %u lx %u", st.l2, st.r2, st.lx);

    CHECK(usbpad_parse_xinput_wireless(r, 17, &st) == XW_NONE, "short report taken");
    CHECK(usbpad_parse_xinput_wireless(r, 1, &st) == XW_NONE, "1 byte taken");
}

/* What octet sends the receiver, 12 bytes each (as Linux's xpad). */
static void test_xinput_wireless_out(void)
{
    static const unsigned char inquiry[X360W_OUT] = { 0x08, 0x00, 0x0F, 0xC0 };
    static const unsigned char led1[X360W_OUT] = { 0x00, 0x00, 0x08, 0x46 };
    static const unsigned char led4[X360W_OUT] = { 0x00, 0x00, 0x08, 0x49 };
    static const unsigned char rumble[X360W_OUT] = { 0x00, 0x01, 0x0F, 0xC0, 0x00, 200, 30 };
    unsigned char p[X360W_OUT];

    memset(p, 0xAA, sizeof p);
    usbpad_x360w_inquiry(p);
    CHECK(!memcmp(p, inquiry, sizeof p), "inquiry");
    memset(p, 0xAA, sizeof p);
    usbpad_x360w_led(1, p);
    CHECK(!memcmp(p, led1, sizeof p), "LED of player 1: %02x", p[3]);
    usbpad_x360w_led(4, p);
    CHECK(!memcmp(p, led4, sizeof p), "LED of player 4: %02x", p[3]);
    memset(p, 0xAA, sizeof p);
    usbpad_x360w_rumble(200, 30, p);
    CHECK(!memcmp(p, rumble, sizeof p), "rumble");
}

static void test_string(void)
{
    /* string descriptor: length, type 3, UTF-16LE */
    static const unsigned char name[] = { 22, 3, '8', 0, 'B', 0, 'i', 0, 't', 0, 'D', 0, 'o', 0, ' ', 0,
                                          '2', 0, 'C', 0, ' ', 0 };
    static const unsigned char odd[] = { 8, 3, 'A', 0, 0xE9, 0, 0x3A, 0x26 };
    char s[64];

    CHECK(usbdesc_string(name, sizeof name, s, sizeof s) && !strcmp(s, "8BitDo 2C"), "string \"%s\"", s);
    CHECK(usbdesc_string(odd, sizeof odd, s, sizeof s) && !strcmp(s, "A??"), "non-ASCII \"%s\"", s);
    CHECK(usbdesc_string(name, sizeof name, s, 5) && !strcmp(s, "8Bit"), "cut \"%s\"", s);
    CHECK(!usbdesc_string(name, 1, s, sizeof s), "1 byte taken");
    CHECK(!usbdesc_string((const unsigned char[]){ 4, 2, 'A', 0 }, 4, s, sizeof s), "not a string taken");
    CHECK(!usbdesc_string((const unsigned char[]){ 4, 3, ' ', 0 }, 4, s, sizeof s), "blank taken");
}

int main(void)
{
    test_string();
    test_choose();
    test_names();
    test_xinput();
    test_xinput_wireless();
    test_xinput_wireless_out();
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}
