#include "usbpad.h"
#include "log.h"
#include "mapswitch.h"
#include "usbdesc.h"
#include "util.h"

#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define N_RD        4           /* reads kept pending on the IN endpoint */
#define EP_OUT      N_RD        /* transfer index of the OUT endpoint, if any */
#define RD_MAX      64
#define T_ALIVE     1000        /* ms between checks that the device is still there */
#define N_BUS       4
#define N_ADDR      16

/* Per /dev/ugenB.A: held by an open usbpad, or looked at and not a pad. A
 * node not a pad is not opened again until it changes (a device enumerating
 * anew gets a new node), so the scan can run often: the USB Wireless
 * Adapter 2 shows its XInput identity for under a second. */
static unsigned char g_held[N_BUS][N_ADDR];
static struct { ino_t ino; long ctime, seen; unsigned char set; } g_not_pad[N_BUS][N_ADDR];
static char g_reject[96];           /* what try_node last found not to be a pad */
static char g_logged[N_BUS][N_ADDR][96];    /* per node: the last one logged (a Switch Pro pad
                                               not set up enumerates again every few seconds) */
#define T_NOT_PAD   2000        /* ms a node found not to be a pad is left alone, unless it changes */

struct usbpad {
    int fd;
    int bus, addr;
    char path[24];
    char name[64];
    int kind;                   /* USBPAD_* (usbdesc.h) */
    uint8_t ep_in, ep_out;
    uint16_t mps, mps_out;
    struct usb_fs_endpoint ep[N_RD + 1];
    void *bufp[N_RD + 1][1];
    uint32_t lenp[N_RD + 1][1];
    unsigned char buf[N_RD + 1][RD_MAX];
    unsigned char busy[N_RD + 1];
    long t_alive;
    int logged_first;
    unsigned char rumble[2], rumble_sent[2];    /* large, small motor: wanted, last sent */
    int rumble_pending;
    long rumble_at;                 /* ms: last rumble packet sent */
    int off_left;                   /* times "off" is still said again: a lost one leaves the motors on */
    switch_sticks swcal;            /* Switch Pro: stick centres and reach */
    unsigned char swcount;          /* Switch Pro: output packet number, 0..15 */
    struct x360rx *rx;              /* set: one controller of an Xbox 360 receiver (fd unused) */
    int sub;                        /* which one, 0..3 */
};

static int dead_errno(int e)
{
    return e == ENXIO || e == ENODEV || e == EIO || e == EBADF || e == ENOENT;
}

/* The full configuration descriptor: its length, -1 if it could not be read. */
static int read_config(int fd, unsigned char *cfg, int size)
{
    struct usb_gen_descriptor gd;

    memset(&gd, 0, sizeof gd);
    gd.ugd_data = cfg;
    gd.ugd_maxlen = (uint16_t)size;
    gd.ugd_config_index = 0xFF;
    if (ioctl(fd, USB_GET_FULL_DESC, &gd) != 0) return -1;
    return gd.ugd_actlen < size ? gd.ugd_actlen : size;
}

/* Sends one interrupt OUT transfer and waits for it, a short while. */
static int send_out(usbpad *u, const unsigned char *data, int n)
{
    struct usb_fs_start st;
    struct usb_fs_complete done;
    long t0;

    if (!u->ep_out || n > u->mps_out || n > RD_MAX) return 0;
    memcpy(u->buf[EP_OUT], data, (size_t)n);
    u->lenp[EP_OUT][0] = (uint32_t)n;
    u->ep[EP_OUT].nFrames = 1;
    u->ep[EP_OUT].aFrames = 0;
    u->ep[EP_OUT].status = 0;
    memset(&st, 0, sizeof st);
    st.ep_index = EP_OUT;
    if (ioctl(u->fd, USB_FS_START, &st) != 0) return 0;
    u->busy[EP_OUT] = 1;
    for (t0 = now_ms(); now_ms() - t0 < 100; usleep(1000)) {
        memset(&done, 0, sizeof done);
        if (ioctl(u->fd, USB_FS_COMPLETE, &done) != 0) continue;
        u->busy[done.ep_index] = 0;
        if (done.ep_index == EP_OUT) return u->ep[EP_OUT].status == 0;
    }
    return 0;
}

/* A control transfer from the device; the bytes read, -1 if it failed. */
static int ctrl_in(int fd, int type, int req, int value, int index, unsigned char *buf, int len)
{
    struct usb_ctl_request r;

    memset(&r, 0, sizeof r);
    r.ucr_data = buf;
    r.ucr_flags = 0x0004;                       /* USB_SHORT_XFER_OK (usbdi.h, kernel-only header) */
    r.ucr_request.bmRequestType = (uint8_t)type;
    r.ucr_request.bRequest = (uint8_t)req;
    USETW(r.ucr_request.wValue, value);
    USETW(r.ucr_request.wIndex, index);
    USETW(r.ucr_request.wLength, len);
    if (ioctl(fd, USB_DO_REQUEST, &r) != 0) return -1;
    return r.ucr_actlen;
}

/* What Windows asks of an XInput device when it arrives: the Microsoft OS
 * string descriptor (0xEE) and the XUSB driver's vendor request. The USB
 * Wireless Adapter 2 picks its mode from the host it sees ("automatic mode
 * switch supports Windows and Switch"): answered like this, it stays in
 * XInput on its own. Pads that do not know them refuse, which is harmless. */
static void xinput_windows_hello(usbpad *u)
{
    unsigned char buf[64];
    int os, xusb;

    memset(buf, 0, sizeof buf);
    os = ctrl_in(u->fd, UT_READ_DEVICE, UR_GET_DESCRIPTOR, 0x03EE, 0, buf, 18);
    memset(buf, 0, sizeof buf);
    xusb = ctrl_in(u->fd, 0xC1, 0x01, 0x0100, 0x0000, buf, 20);
    log_line("usb: %s: Windows hello: OS string %d, XUSB request %d", u->path, os, xusb);
}

/* String descriptor `index` (US English), as ASCII. A standard GET_DESCRIPTOR. */
static int read_string(int fd, int index, char *out, size_t size)
{
    struct usb_ctl_request req;
    unsigned char buf[255];

    if (index == 0) return 0;
    memset(&req, 0, sizeof req);
    memset(buf, 0, sizeof buf);
    req.ucr_data = buf;
    req.ucr_flags = 0x0004;                     /* USB_SHORT_XFER_OK (usbdi.h, kernel-only header) */
    req.ucr_request.bmRequestType = UT_READ_DEVICE;
    req.ucr_request.bRequest = UR_GET_DESCRIPTOR;
    USETW(req.ucr_request.wValue, 0x0300 | index);
    USETW(req.ucr_request.wIndex, 0x0409);
    USETW(req.ucr_request.wLength, sizeof buf);
    if (ioctl(fd, USB_DO_REQUEST, &req) != 0) return 0;
    return usbdesc_string(buf, req.ucr_actlen, out, size);
}

static int start_read(usbpad *u, int i)
{
    struct usb_fs_start st;

    u->lenp[i][0] = u->mps;
    u->ep[i].nFrames = 1;
    u->ep[i].aFrames = 0;
    u->ep[i].status = 0;
    memset(&st, 0, sizeof st);
    st.ep_index = (uint8_t)i;
    if (ioctl(u->fd, USB_FS_START, &st) != 0) return dead_errno(errno) ? -1 : 0;
    u->busy[i] = 1;
    return 1;
}

/* ---- the Xbox 360 Wireless Receiver --------------------------------------
 *
 * Up to four controllers on one device node, one ff/5d/81 interface each
 * (a ugen node opens only once, so they share its fd). The receiver stays
 * open in here from the time it is plugged in, holding no slot; a controller
 * joining it (08 80, or a first report) becomes a pad of its own, a usbpad
 * with `rx` set, which usbpad_open hands out like any other. The controller
 * leaving (08 00) ends that pad and frees its slot; the receiver waits on.
 * Each controller gets the light of its place on the receiver, 1 to 4. */
#define RX_MAX      4                           /* receivers at once */
#define RX_SUBS     USBDESC_X360W_MAX
#define RX_RD       N_RD                        /* reads kept pending per controller */
#define RX_OUT(k)   (RX_SUBS * RX_RD + (k))     /* transfer index of controller k's OUT endpoint */
#define RX_NEP      (RX_SUBS * RX_RD + RX_SUBS)

typedef struct {
    uint8_t ep_in, ep_out;              /* ep_out 0: none (no light, no rumble) */
    uint16_t mps_in, mps_out;
    int present;                        /* a controller is on it */
    usbpad *pad;                        /* its pad, while one is out */
    int left;                           /* it left while its pad was out: the pad's next poll ends it */
    int fresh;                          /* st not yet taken by the pad */
    pad_state st;
    int inquiry, led;                   /* still to send */
    unsigned char rumble[2], rumble_sent[2];
    int rumble_pending;
} rx_sub;

struct x360rx {
    int fd, bus, addr;
    char path[24];
    char name[64];
    int nsub;
    int gone;                           /* unplugged: freed once its last pad is closed */
    long t_alive;
    rx_sub sub[RX_SUBS];
    struct usb_fs_endpoint ep[RX_NEP];
    void *bufp[RX_NEP][1];
    uint32_t lenp[RX_NEP][1];
    unsigned char buf[RX_NEP][RD_MAX];
    unsigned char busy[RX_NEP];
};

static struct x360rx *g_rx[RX_MAX];

static int rx_start(struct x360rx *rx, int i, int len)
{
    struct usb_fs_start st;

    rx->lenp[i][0] = (uint32_t)len;
    rx->ep[i].nFrames = 1;
    rx->ep[i].aFrames = 0;
    rx->ep[i].status = 0;
    memset(&st, 0, sizeof st);
    st.ep_index = (uint8_t)i;
    if (ioctl(rx->fd, USB_FS_START, &st) != 0) return dead_errno(errno) ? -1 : 0;
    rx->busy[i] = 1;
    return 1;
}

static int rx_has_pads(const struct x360rx *rx)
{
    int k;

    for (k = 0; k < rx->nsub; k++)
        if (rx->sub[k].pad) return 1;
    return 0;
}

static void rx_free(struct x360rx *rx)
{
    struct usb_fs_uninit un;
    int j;

    for (j = 0; j < RX_MAX; j++)
        if (g_rx[j] == rx) g_rx[j] = NULL;
    if (rx->bus >= 0 && rx->bus < N_BUS && rx->addr >= 0 && rx->addr < N_ADDR) g_held[rx->bus][rx->addr] = 0;
    memset(&un, 0, sizeof un);
    ioctl(rx->fd, USB_FS_UNINIT, &un);
    close(rx->fd);
    free(rx);
}

static void rx_lost(struct x360rx *rx, const char *what)
{
    log_line("usb: %s: gone (%s errno %d)", rx->path, what, errno);
    rx->gone = 1;
}

/* Sets the receiver up on u's open node: 1 if it now holds the fd. */
static int rx_open(usbpad *u, uint16_t vid, uint16_t pid, const unsigned char *cfg, int clen)
{
    usbdesc_pick w[RX_SUBS];
    struct usb_fs_init init;
    struct x360rx *rx;
    int slot, n, k, i;

    n = usbdesc_x360w(cfg, clen, w);
    for (slot = 0; slot < RX_MAX && g_rx[slot]; slot++)
        ;
    if (n == 0 || slot == RX_MAX || !(rx = calloc(1, sizeof *rx))) return 0;
    rx->fd = u->fd;
    rx->bus = u->bus;
    rx->addr = u->addr;
    snprintf(rx->path, sizeof rx->path, "%s", u->path);
    snprintf(rx->name, sizeof rx->name, "%s", u->name);
    rx->nsub = n;
    for (i = 0; i < RX_NEP; i++) {
        rx->bufp[i][0] = rx->buf[i];
        rx->lenp[i][0] = RD_MAX;
        rx->ep[i].ppBuffer = rx->bufp[i];
        rx->ep[i].pLength = rx->lenp[i];
        rx->ep[i].nFrames = 1;
        rx->ep[i].flags = i >= RX_OUT(0) ? 0 : USB_FS_FLAG_SINGLE_SHORT_OK;
    }
    memset(&init, 0, sizeof init);
    init.pEndpoints = rx->ep;
    init.ep_index_max = RX_NEP;
    if (ioctl(rx->fd, USB_FS_INIT, &init) != 0) {
        log_line("usb: %s: init errno %d", rx->path, errno);
        free(rx);
        return 0;
    }
    for (k = 0; k < n; k++) {
        rx_sub *s = &rx->sub[k];
        struct usb_fs_open op;

        s->ep_in = w[k].ep_in;
        s->mps_in = w[k].mps_in && w[k].mps_in <= RD_MAX ? w[k].mps_in : RD_MAX;
        for (i = k * RX_RD; i < (k + 1) * RX_RD; i++) {
            memset(&op, 0, sizeof op);
            op.ep_index = (uint8_t)i;
            op.ep_no = s->ep_in;
            op.max_bufsize = s->mps_in;
            op.max_frames = 1;
            if (ioctl(rx->fd, USB_FS_OPEN, &op) != 0) {
                struct usb_fs_uninit un;
                log_line("usb: %s: open endpoint %#x errno %d", rx->path, s->ep_in, errno);
                memset(&un, 0, sizeof un);
                ioctl(rx->fd, USB_FS_UNINIT, &un);
                free(rx);
                return 0;
            }
        }
        if (w[k].ep_out) {
            s->ep_out = w[k].ep_out;
            s->mps_out = w[k].mps_out && w[k].mps_out <= RD_MAX ? w[k].mps_out : 32;
            memset(&op, 0, sizeof op);
            op.ep_index = (uint8_t)RX_OUT(k);
            op.ep_no = s->ep_out;
            op.max_bufsize = s->mps_out;
            op.max_frames = 1;
            if (ioctl(rx->fd, USB_FS_OPEN, &op) != 0) {
                log_line("usb: %s: open endpoint %#x errno %d (controller %d: no light, no rumble)", rx->path,
                         s->ep_out, errno, k + 1);
                s->ep_out = 0;
            }
        }
        /* A controller already on it said so before octet was there: asked
         * again, the receiver answers 08 80 (or 08 00 if there is none). */
        s->inquiry = s->ep_out != 0;
    }
    rx->t_alive = now_ms();
    g_rx[slot] = rx;
    g_held[rx->bus][rx->addr] = 1;
    log_line("usb: %s %04x:%04x \"%s\", Xbox 360 receiver, %d controller(s): endpoints %#x %#x %#x %#x", rx->path,
             vid, pid, rx->name, n, rx->sub[0].ep_in, n > 1 ? rx->sub[1].ep_in : 0, n > 2 ? rx->sub[2].ep_in : 0,
             n > 3 ? rx->sub[3].ep_in : 0);
    return 1;
}

static void rx_packet(struct x360rx *rx, int k, const unsigned char *r, int n)
{
    rx_sub *s = &rx->sub[k];
    pad_state st;
    int w = usbpad_parse_xinput_wireless(r, n, &st);

    if (w == XW_NONE) return;
    if (w == XW_LEFT) {
        if (!s->present) return;
        s->present = 0;
        s->fresh = 0;
        s->led = 0;
        s->rumble_pending = 0;
        if (s->pad) s->left = 1;
        log_line("usb: %s: controller %d left the receiver", rx->path, k + 1);
        return;
    }
    if (!s->present) {
        s->present = 1;
        s->led = s->ep_out != 0;
        s->rumble_sent[0] = s->rumble_sent[1] = 0;
        log_line("usb: %s: controller %d on the receiver", rx->path, k + 1);
    }
    if (w == XW_INPUT) {
        s->st = st;
        s->fresh = 1;
    }
}

/* One packet to controller k, when its OUT endpoint is free: the inquiry,
 * then its light, then rumble. */
static void rx_flush(struct x360rx *rx, int k)
{
    rx_sub *s = &rx->sub[k];
    int o = RX_OUT(k);

    if (!s->ep_out || rx->busy[o]) return;
    if (s->inquiry) usbpad_x360w_inquiry(rx->buf[o]);
    else if (s->led) usbpad_x360w_led(k + 1, rx->buf[o]);
    else if (s->rumble_pending && s->present) usbpad_x360w_rumble(s->rumble[0], s->rumble[1], rx->buf[o]);
    else return;
    if (rx_start(rx, o, X360W_OUT) <= 0) return;
    if (s->inquiry) {
        s->inquiry = 0;
    } else if (s->led) {
        s->led = 0;
        log_line("usb: %s: controller %d: light set (player %d)", rx->path, k + 1, k + 1);
    } else {
        s->rumble_sent[0] = s->rumble[0];
        s->rumble_sent[1] = s->rumble[1];
        s->rumble_pending = 0;
    }
}

/* Takes whatever came in, for every controller; sends what is waiting. */
static void rx_pump(struct x360rx *rx)
{
    struct usb_fs_complete done;
    long now = now_ms();
    int i, k;

    if (rx->gone) return;
    for (k = 0; k < rx->nsub; k++)
        for (i = k * RX_RD; i < (k + 1) * RX_RD; i++)
            if (!rx->busy[i] && rx_start(rx, i, rx->sub[k].mps_in) < 0) {
                rx_lost(rx, "start");
                return;
            }
    for (;;) {
        memset(&done, 0, sizeof done);
        if (ioctl(rx->fd, USB_FS_COMPLETE, &done) != 0) {
            if (errno != EBUSY && dead_errno(errno)) {
                rx_lost(rx, "complete");
                return;
            }
            break;
        }
        i = done.ep_index;
        if (i >= RX_NEP) continue;
        rx->busy[i] = 0;
        if (i >= RX_OUT(0) || rx->ep[i].status || !rx->ep[i].aFrames) continue;
        rx_packet(rx, i / RX_RD, rx->buf[i], (int)rx->lenp[i][0]);
    }
    for (k = 0; k < rx->nsub; k++) rx_flush(rx, k);
    if (now - rx->t_alive >= T_ALIVE) {
        struct usb_device_descriptor dd;
        rx->t_alive = now;
        if (access(rx->path, F_OK) != 0 || ioctl(rx->fd, USB_GET_DEVICE_DESC, &dd) != 0) rx_lost(rx, "check");
    }
}

/* A controller on a receiver with no pad out yet, as a new pad. NULL if none.
 * Receivers unplugged with no pad out are let go here. */
static usbpad *rx_next_pad(void)
{
    int j, k;

    for (j = 0; j < RX_MAX; j++) {
        struct x360rx *rx = g_rx[j];
        if (!rx) continue;
        rx_pump(rx);
        if (rx->gone) {
            if (!rx_has_pads(rx)) rx_free(rx);
            continue;
        }
        for (k = 0; k < rx->nsub; k++) {
            rx_sub *s = &rx->sub[k];
            usbpad *u;
            if (!s->present || s->pad) continue;
            if (!(u = calloc(1, sizeof *u))) return NULL;
            u->fd = -1;
            u->bus = u->addr = -1;
            u->kind = USBPAD_XINPUT_WIRELESS;
            u->rx = rx;
            u->sub = k;
            snprintf(u->path, sizeof u->path, "%s", rx->path);
            /* the first keeps the receiver's name (and the settings kept under it) */
            if (k == 0) snprintf(u->name, sizeof u->name, "%s", rx->name);
            else snprintf(u->name, sizeof u->name, "%.56s #%d", rx->name, k + 1);
            s->pad = u;
            s->left = 0;
            return u;
        }
    }
    return NULL;
}

static int rx_pad_poll(usbpad *u, pad_state *st)
{
    struct x360rx *rx = u->rx;
    rx_sub *s = &rx->sub[u->sub];

    rx_pump(rx);
    if (rx->gone || s->left) return -1;
    if (!s->fresh) return 0;
    *st = s->st;
    s->fresh = 0;
    if (!u->logged_first) {
        u->logged_first = 1;
        log_line("usb: %s: controller %d: first report", rx->path, u->sub + 1);
    }
    return 1;
}

static void rx_pad_close(usbpad *u)
{
    struct x360rx *rx = u->rx;
    rx_sub *s = &rx->sub[u->sub];

    s->pad = NULL;
    s->left = 0;
    free(u);
    if (rx->gone && !rx_has_pads(rx)) rx_free(rx);
}

static void rx_rumble(struct x360rx *rx, int k, uint8_t large, uint8_t small)
{
    rx_sub *s = &rx->sub[k];

    s->rumble[0] = large;
    s->rumble[1] = small;
    s->rumble_pending = large != s->rumble_sent[0] || small != s->rumble_sent[1];
}

void usbpad_let_go(void)
{
    int j;

    for (j = 0; j < RX_MAX; j++)
        if (g_rx[j] && !rx_has_pads(g_rx[j])) rx_free(g_rx[j]);
}

/* ---- the Switch Pro Controller's setup over USB --------------------------
 *
 * Until the host has done this, the pad (or the USB Wireless Adapter 2 in its
 * Switch mode) sends nothing but a status and enumerates again every few
 * seconds. As SDL does it (BTrySetupUSB and after): the handshake 80 02, high
 * speed 80 03, 80 02 again, then 80 04 "stay on USB"; then subcommands on
 * report 01: the full input report 0x30, vibration on, player 1's light.
 * Done once at connection, a few hundred milliseconds at most. */

/* One read on transfer 0, waiting at most `ms`. Its length, 0 if none. */
static int read_once(usbpad *u, unsigned char *out, int ms)
{
    struct usb_fs_complete done;
    long t0 = now_ms();

    if (!u->busy[0] && start_read(u, 0) <= 0) return 0;
    while (now_ms() - t0 < ms) {
        memset(&done, 0, sizeof done);
        if (ioctl(u->fd, USB_FS_COMPLETE, &done) != 0) {
            usleep(1000);
            continue;
        }
        if (done.ep_index > N_RD) continue;
        u->busy[done.ep_index] = 0;
        if (done.ep_index != 0) continue;
        if (u->ep[0].status || !u->ep[0].aFrames) return 0;
        memcpy(out, u->buf[0], RD_MAX);
        return (int)u->lenp[0][0];
    }
    return 0;
}

/* Waits for a reply whose first byte is `id` and byte `at` is `sub` (sub < 0:
 * any). 1 if it came within `ms`. Other reports on the way are dropped. */
static int wait_reply(usbpad *u, int id, int at, int sub, int ms)
{
    unsigned char r[RD_MAX];
    long t0 = now_ms();

    while (now_ms() - t0 < ms) {
        int n = read_once(u, r, ms - (int)(now_ms() - t0));
        if (n > at && r[0] == id && (sub < 0 || r[at] == sub)) return 1;
    }
    return 0;
}

static int switch_proprietary(usbpad *u, int cmd, int wait)
{
    unsigned char p[64];
    int tries;

    for (tries = 0; tries < 3; tries++) {
        memset(p, 0, sizeof p);
        p[0] = 0x80;
        p[1] = (unsigned char)cmd;
        if (!send_out(u, p, sizeof p)) continue;
        if (!wait || wait_reply(u, 0x81, 1, cmd, 100)) return 1;
    }
    return 0;
}

static int switch_subcommand(usbpad *u, int sub, const unsigned char *args, int n)
{
    unsigned char p[64];
    int tries;

    for (tries = 0; tries < 3; tries++) {
        memset(p, 0, sizeof p);
        p[0] = 0x01;
        p[1] = u->swcount;
        u->swcount = (unsigned char)((u->swcount + 1) & 0x0F);
        switch_rumble_encode(0, 0, p + 2);          /* no rumble */
        p[10] = (unsigned char)sub;
        if (n > 0) memcpy(p + 11, args, (size_t)n);
        if (!send_out(u, p, sizeof p)) continue;
        if (wait_reply(u, 0x21, 14, sub, 100)) return 1;
    }
    return 0;
}

static void switch_setup(usbpad *u)
{
    static const unsigned char full = 0x30, on = 0x01, player1 = 0x01;
    int hs, fu, mode, vib, led;

    switch_sticks_reset(&u->swcal);
    hs = switch_proprietary(u, 0x02, 1);
    switch_proprietary(u, 0x03, 1);                 /* some pads do not answer: no matter */
    switch_proprietary(u, 0x02, 1);
    fu = switch_proprietary(u, 0x04, 0);
    mode = switch_subcommand(u, 0x03, &full, 1);
    vib = switch_subcommand(u, 0x48, &on, 1);
    led = switch_subcommand(u, 0x30, &player1, 1);
    log_line("usb: %s: Switch Pro setup: handshake %s, USB %s, full reports %s, vibration %s, light %s", u->path,
             hs ? "ok" : "no answer", fu ? "ok" : "failed", mode ? "ok" : "no answer", vib ? "ok" : "no answer",
             led ? "ok" : "no answer");
}

/* *not_pad: set when the device answered and is not a pad (as opposed to a
 * failure on the way, which is tried again). */
static usbpad *try_node(int bus, int addr, int *not_pad)
{
    static const char *kinds[] = { "", "8BitDo HID (DInput)", "XInput", "Switch Pro", "Xbox 360 wireless" };
    struct usb_device_descriptor dd;
    struct usb_device_info di;
    struct usb_fs_init init;
    usbdesc_pick pick;
    unsigned char cfg[1024];
    int clen;
    char maker[32] = "";
    const char *known;
    usbpad *u;
    int i;

    u = calloc(1, sizeof *u);
    if (!u) return NULL;
    u->bus = bus;
    u->addr = addr;
    snprintf(u->path, sizeof u->path, "/dev/ugen%d.%d", bus, addr);
    u->fd = open(u->path, O_RDWR);
    if (u->fd < 0) goto fail;
    if (ioctl(u->fd, USB_GET_DEVICE_DESC, &dd) != 0) goto fail;
    clen = read_config(u->fd, cfg, sizeof cfg);
    u->kind = clen < 0 ? USBPAD_NONE : usbdesc_choose(cfg, clen, UGETW(dd.idVendor), UGETW(dd.idProduct), &pick);
    if (u->kind == USBPAD_NONE) {
        char prod[48] = "";
        read_string(u->fd, dd.iProduct, prod, sizeof prod);
        snprintf(g_reject, sizeof g_reject, "%04x:%04x \"%s\"", UGETW(dd.idVendor), UGETW(dd.idProduct), prod);
        *not_pad = 1;
        goto fail;
    }

    /* The product name: USB_GET_DEVICEINFO fails on the 8BitDo dongle, the
     * string descriptor itself does not. A name known for its id wins. */
    memset(&di, 0, sizeof di);
    read_string(u->fd, dd.iManufacturer, maker, sizeof maker);
    if ((known = usbdesc_known_name(UGETW(dd.idVendor), UGETW(dd.idProduct), maker)))
        snprintf(u->name, sizeof u->name, "%s", known);
    else if (!read_string(u->fd, dd.iProduct, u->name, sizeof u->name)) {
        if (ioctl(u->fd, USB_GET_DEVICEINFO, &di) == 0 && di.udi_product[0])
            snprintf(u->name, sizeof u->name, "%.60s", di.udi_product);
        else
            snprintf(u->name, sizeof u->name, "%s", UGETW(dd.idVendor) == VID_8BITDO ? "8BitDo" : "USB controller");
    }

    /* An Xbox 360 receiver stays open in here; its controllers become pads
     * as they join (usbpad_open). */
    if (u->kind == USBPAD_XINPUT_WIRELESS) {
        if (rx_open(u, UGETW(dd.idVendor), UGETW(dd.idProduct), cfg, clen)) {
            free(u);                                /* the receiver has its fd now */
            return NULL;
        }
        snprintf(g_reject, sizeof g_reject, "%04x:%04x \"%s\" (receiver not set up)", UGETW(dd.idVendor),
                 UGETW(dd.idProduct), u->name);
        *not_pad = 1;
        goto fail;
    }
    u->ep_in = pick.ep_in;
    u->mps = pick.mps_in;
    if (u->mps == 0 || u->mps > RD_MAX) u->mps = RD_MAX;
    if ((u->kind == USBPAD_XINPUT || u->kind == USBPAD_SWITCH) && pick.ep_out) {
        u->ep_out = pick.ep_out;
        u->mps_out = pick.mps_out ? pick.mps_out : 32;
        if (u->mps_out > RD_MAX) u->mps_out = RD_MAX;
    }

    for (i = 0; i <= N_RD; i++) {
        u->bufp[i][0] = u->buf[i];
        u->lenp[i][0] = i == EP_OUT ? u->mps_out : u->mps;
        u->ep[i].ppBuffer = u->bufp[i];
        u->ep[i].pLength = u->lenp[i];
        u->ep[i].nFrames = 1;
        u->ep[i].flags = i == EP_OUT ? 0 : USB_FS_FLAG_SINGLE_SHORT_OK;
    }
    memset(&init, 0, sizeof init);
    init.pEndpoints = u->ep;
    init.ep_index_max = N_RD + 1;
    if (ioctl(u->fd, USB_FS_INIT, &init) != 0) {
        log_line("usb: %s: init errno %d", u->path, errno);
        goto fail;
    }
    for (i = 0; i < N_RD; i++) {
        struct usb_fs_open op;
        memset(&op, 0, sizeof op);
        op.ep_index = (uint8_t)i;
        op.ep_no = u->ep_in;
        op.max_bufsize = u->mps;
        op.max_frames = 1;
        if (ioctl(u->fd, USB_FS_OPEN, &op) != 0) {
            log_line("usb: %s: open endpoint %#x errno %d", u->path, u->ep_in, errno);
            usbpad_close(u);
            return NULL;
        }
    }
    if (u->ep_out) {
        struct usb_fs_open op;
        memset(&op, 0, sizeof op);
        op.ep_index = EP_OUT;
        op.ep_no = u->ep_out;
        op.max_bufsize = u->mps_out;
        op.max_frames = 1;
        if (ioctl(u->fd, USB_FS_OPEN, &op) != 0) {
            log_line("usb: %s: open endpoint %#x errno %d (no output)", u->path, u->ep_out, errno);
            u->ep_out = 0;
        }
    }
    u->t_alive = now_ms();
    log_line("usb: %s %04x:%04x \"%s\", %s interface %u, reading endpoint %#x (%u bytes)", u->path,
             UGETW(dd.idVendor), UGETW(dd.idProduct), u->name, (size_t)u->kind < sizeof kinds / sizeof kinds[0] ? kinds[u->kind] : "?", pick.iface, u->ep_in, u->mps);
    /* A keyboard or mouse beside the pad (the USB Wireless Adapter 2's macros
     * in XInput mode): the console's own driver lets go of it, so the console
     * does not list a keyboard and a mouse among its accessories. */
    for (i = 0; i < 32; i++)
        if (pick.hide & (1u << i)) {
            int n = i;
            log_line("usb: %s: interface %d (keyboard/mouse) hidden from the console: %s", u->path, i,
                     ioctl(u->fd, USB_IFACE_DRIVER_DETACH, &n) == 0 ? "ok" : "failed");
        }
    if (u->kind == USBPAD_SWITCH) switch_setup(u);
    if (u->kind == USBPAD_XINPUT) {
        xinput_windows_hello(u);
        /* The LED of player 1, as a PC sets it: some XInput pads report only after it. */
        static const unsigned char led[3] = { 0x01, 0x03, 0x06 };
        log_line("usb: %s: XInput LED %s", u->path,
                 !u->ep_out ? "not sent (no OUT endpoint)" : send_out(u, led, 3) ? "set" : "not acknowledged");
    }
    g_held[bus][addr] = 1;
    return u;

fail:
    if (u->fd >= 0) close(u->fd);
    free(u);
    return NULL;
}

usbpad *usbpad_open(void)
{
    long now = now_ms();
    int bus, addr, not_pad;
    usbpad *rxpad;

    if ((rxpad = rx_next_pad())) return rxpad;

    for (bus = 0; bus < N_BUS; bus++)
        for (addr = 2; addr < N_ADDR; addr++) {
            char path[24];
            struct stat sb;
            usbpad *u;
            if (bus == 0 && addr == 2) continue;        /* the internal Bluetooth chip: never touched */
            if (g_held[bus][addr]) continue;
            snprintf(path, sizeof path, "/dev/ugen%d.%d", bus, addr);
            if (stat(path, &sb) != 0) {
                g_not_pad[bus][addr].set = 0;
                continue;
            }
            if (g_not_pad[bus][addr].set && g_not_pad[bus][addr].ino == sb.st_ino &&
                g_not_pad[bus][addr].ctime == (long)sb.st_ctime && now - g_not_pad[bus][addr].seen < T_NOT_PAD)
                continue;                               /* looked at a moment ago, unchanged */
            not_pad = 0;
            if ((u = try_node(bus, addr, &not_pad))) {
                g_not_pad[bus][addr].set = 0;
                return u;
            }
            /* Logged once per device: what is plugged in and not read, to
             * tell why a controller does nothing (another mode, say). */
            if (not_pad && strcmp(g_logged[bus][addr], g_reject) != 0) {
                log_line("usb: %s %s: not read by octet", path, g_reject);
                snprintf(g_logged[bus][addr], sizeof g_logged[bus][addr], "%s", g_reject);
            }
            g_not_pad[bus][addr].set = (unsigned char)not_pad;
            g_not_pad[bus][addr].ino = sb.st_ino;
            g_not_pad[bus][addr].ctime = (long)sb.st_ctime;
            g_not_pad[bus][addr].seen = now;
        }
    return NULL;
}

const char *usbpad_name(const usbpad *u)
{
    return u && u->name[0] ? u->name : "USB controller";
}

const char *usbpad_mode(const usbpad *u)
{
    if (!u) return "DInput";
    return u->kind == USBPAD_XINPUT || u->kind == USBPAD_XINPUT_WIRELESS ? "XInput"
           : u->kind == USBPAD_SWITCH                                   ? "Switch"
                                                                        : "DInput";
}

/* Starts an OUT transfer without waiting: its completion comes through
 * usbpad_poll. 0 if it could not start. */
static int start_out(usbpad *u, const unsigned char *data, int n)
{
    struct usb_fs_start st;

    if (!u->ep_out || u->busy[EP_OUT] || n > u->mps_out || n > RD_MAX) return 0;
    memcpy(u->buf[EP_OUT], data, (size_t)n);
    u->lenp[EP_OUT][0] = (uint32_t)n;
    u->ep[EP_OUT].nFrames = 1;
    u->ep[EP_OUT].aFrames = 0;
    u->ep[EP_OUT].status = 0;
    memset(&st, 0, sizeof st);
    st.ep_index = EP_OUT;
    if (ioctl(u->fd, USB_FS_START, &st) != 0) return 0;
    u->busy[EP_OUT] = 1;
    return 1;
}

int usbpad_can_rumble(const usbpad *u)
{
    if (u && u->rx) return u->rx->sub[u->sub].ep_out != 0;
    return u && (u->kind == USBPAD_XINPUT || u->kind == USBPAD_SWITCH) && u->ep_out;
}

void usbpad_rumble(usbpad *u, uint8_t large, uint8_t small)
{
    if (!usbpad_can_rumble(u)) return;
    if (u->rx) {
        rx_rumble(u->rx, u->sub, large, small);
        return;
    }
    u->rumble[0] = large;
    u->rumble[1] = small;
    u->rumble_pending = large != u->rumble_sent[0] || small != u->rumble_sent[1];
}

/* Rumble, sent when the OUT endpoint is free; a newer value waiting replaces
 * an older one.
 *   XInput:     00 08 00 <large> <small> 00 00 00
 *   Switch Pro: report 0x10, packet number, 8 rumble bytes (mapswitch.c),
 *               sent again every 50 ms while on, as SDL does: the pad stops
 *               rumbling when it is not refreshed. */
#define T_SWITCH_RUMBLE 50

static void rumble_flush(usbpad *u, long now)
{
    unsigned char r[64];
    int n;

    if (u->kind == USBPAD_SWITCH && (u->rumble_sent[0] || u->rumble_sent[1]) && now - u->rumble_at >= T_SWITCH_RUMBLE)
        u->rumble_pending = 1;
    if (u->off_left && !u->rumble_pending && now - u->rumble_at >= 150) {
        u->off_left--;
        u->rumble_pending = 1;
    }
    if (!u->rumble_pending || u->busy[EP_OUT]) return;
    memset(r, 0, sizeof r);
    if (u->kind == USBPAD_SWITCH) {
        r[0] = 0x10;
        r[1] = u->swcount;
        switch_rumble_encode(u->rumble[0], u->rumble[1], r + 2);
        n = 64;
    } else {
        r[1] = 0x08;
        r[3] = u->rumble[0];
        r[4] = u->rumble[1];
        n = 8;
    }
    if (start_out(u, r, n)) {
        if (u->kind == USBPAD_SWITCH) u->swcount = (unsigned char)((u->swcount + 1) & 0x0F);
        u->rumble_at = now;
        if (u->rumble[0] || u->rumble[1]) u->off_left = 3;
        u->rumble_sent[0] = u->rumble[0];
        u->rumble_sent[1] = u->rumble[1];
        u->rumble_pending = 0;
    }
}

int usbpad_poll(usbpad *u, pad_state *st)
{
    struct usb_fs_complete done;
    int i, got = 0;
    long now = now_ms();

    if (u->rx) return rx_pad_poll(u, st);
    for (i = 0; i < N_RD; i++)
        if (!u->busy[i] && start_read(u, i) < 0) {
            log_line("usb: %s: gone (start errno %d)", u->path, errno);
            return -1;
        }
    for (;;) {
        memset(&done, 0, sizeof done);
        if (ioctl(u->fd, USB_FS_COMPLETE, &done) != 0) {
            if (errno != EBUSY && dead_errno(errno)) {
                log_line("usb: %s: gone (complete errno %d)", u->path, errno);
                return -1;
            }
            break;
        }
        i = done.ep_index;
        if (i > N_RD) continue;
        u->busy[i] = 0;
        if (i == EP_OUT) continue;
        if (u->ep[i].status) continue;              /* cancelled or stalled: read again */
        if (!u->ep[i].aFrames) continue;
        if (u->kind == USBPAD_XINPUT ? usbpad_parse_xinput(u->buf[i], (int)u->lenp[i][0], st)
            : u->kind == USBPAD_SWITCH ? switch_parse(u->buf[i], (int)u->lenp[i][0], &u->swcal, st)
                                       : usbpad_parse_8bitdo(u->buf[i], (int)u->lenp[i][0], st)) {
            if (!u->logged_first) {
                u->logged_first = 1;
                log_line("usb: first controller report");
            }
            got = 1;
        }
    }
    rumble_flush(u, now);
    /* A re-enumeration does not always fail the pending reads at once.
     * (USB_GET_DEVICEINFO fails on the 8BitDo dongle, so it is not used.) */
    if (now - u->t_alive >= T_ALIVE) {
        struct usb_device_descriptor dd;
        u->t_alive = now;
        if (access(u->path, F_OK) != 0 || ioctl(u->fd, USB_GET_DEVICE_DESC, &dd) != 0) {
            log_line("usb: %s: gone (errno %d)", u->path, errno);
            return -1;
        }
    }
    return got;
}

void usbpad_close(usbpad *u)
{
    struct usb_fs_uninit un;

    if (!u) return;
    if (u->rx) {
        rx_pad_close(u);
        return;
    }
    if (u->bus >= 0 && u->bus < N_BUS && u->addr >= 0 && u->addr < N_ADDR) g_held[u->bus][u->addr] = 0;
    if (u->fd >= 0) {
        memset(&un, 0, sizeof un);
        ioctl(u->fd, USB_FS_UNINIT, &un);
        close(u->fd);
    }
    free(u);
}
