// The printer as a USB device, exported with the USB/IP protocol to the driver on this computer.
// Protocol: https://docs.kernel.org/usb/usbip_protocol.html
#include "printer/printer.h"

#define USB_PORT(slot) (3240 + (slot))
#define USB_BUS_ID "1-1"
#define USB_MAX_PENDING 32
enum { USB_OFF, USB_CONNECTING, USB_NO_DRIVER, USB_FAILED, USB_PLUGGED };

static SOCKET g_usbListener = INVALID_SOCKET, g_usbLink = INVALID_SOCKET; // g_billLock
static int g_usbState, g_usbSlot;
static unsigned g_usbIdle = 5000; // ms without data until the bill counts as finished, USB has no end of job

typedef struct {
    SOCKET usb, job; // job: the other end is a Printer
    unsigned lastData;
    unsigned seq[USB_MAX_PENDING], room[USB_MAX_PENDING]; // reads waiting for the printer to answer
    int pending;
    BYTE reply[1024];
    int replyLen;
    BYTE buf[16384];
} UsbLink;

static void Put32(BYTE *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static unsigned Get32(const BYTE *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static BOOL SendAll(SOCKET s, const void *data, int n) {
    for (const char *p = data; n > 0;) {
        int k = send(s, p, n, MSG_NOSIGNAL);
        if (k <= 0) return FALSE;
        p += k; n -= k;
    }
    return TRUE;
}
static BOOL RecvAll(SOCKET s, void *data, int n) {
    for (char *p = data; n > 0;) {
        int k = recv(s, p, n, 0);
        if (k <= 0) return FALSE;
        p += k; n -= k;
    }
    return TRUE;
}

static BOOL UsbReply(UsbLink *u, int command, unsigned seq, int status, const void *data, int n, int length) {
    BYTE h[48] = {0};
    Put32(h, command);
    Put32(h + 4, seq);
    Put32(h + 20, status);
    Put32(h + 24, length);
    return SendAll(u->usb, h, sizeof h) && SendAll(u->usb, data, n);
}
static BOOL UsbDone(UsbLink *u, unsigned seq, int status, int length) { return UsbReply(u, 3, seq, status, NULL, 0, length); }
static BOOL UsbData(UsbLink *u, unsigned seq, const void *data, int n) { return UsbReply(u, 3, seq, 0, data, n, n); }

static int UsbString(int index, BYTE *out) {
    char s[64];
    if (!index) { memcpy(out, "\x04\x03\x09\x04", 4); return 4; } // English
    if (index == 1) strcpy(s, "Virtual Bill");
    else if (index == 2) sprintf(s, "Virtual Bill Printer %d", g_usbSlot);
    else if (index == 3) sprintf(s, "VB%04d", g_usbSlot); // Windows ties the USB00x port to it
    else return -1;
    int n = (int)strlen(s);
    out[0] = 2 + 2 * n;
    out[1] = 3;
    for (int i = 0; i < n; i++) { out[2 + 2 * i] = s[i]; out[3 + 2 * i] = 0; }
    return 2 + 2 * n;
}

// Returns the length of the answer, -1 if the request is not supported.
static int UsbControl(const BYTE *setup, BYTE *out) {
    // The ids of the Linux printer gadget
    static const BYTE device[] = {18, 1, 0x00, 0x02, 0, 0, 0, 64, 0x25, 0x05, 0xA8, 0xA4, 0x00, 0x01, 1, 2, 3, 1};
    static const BYTE qualifier[] = {10, 6, 0x00, 0x02, 0, 0, 0, 64, 1, 0};
    static const BYTE config[] = {
        9, 2, 32, 0, 1, 1, 0, 0xC0, 0,
        9, 4, 0, 0, 2, 7, 1, 2, 0, // printer, bidirectional
        7, 5, 0x01, 2, 0x00, 0x02, 0,
        7, 5, 0x82, 2, 0x00, 0x02, 0};
    switch (setup[0] << 8 | setup[1]) {
    case 0x8006: // GET_DESCRIPTOR
        if (setup[3] == 1) { memcpy(out, device, sizeof device); return sizeof device; }
        if (setup[3] == 2) { memcpy(out, config, sizeof config); return sizeof config; }
        if (setup[3] == 3) return UsbString(setup[2], out);
        if (setup[3] == 6) { memcpy(out, qualifier, sizeof qualifier); return sizeof qualifier; }
        return -1;
    case 0x8008: out[0] = 1; return 1; // GET_CONFIGURATION
    case 0x810A: out[0] = 0; return 1; // GET_INTERFACE
    case 0x8000: case 0x8100: case 0x8200: out[0] = setup[0] == 0x80; out[1] = 0; return 2; // GET_STATUS
    case 0x0009: case 0x010B: case 0x0201: return 0; // SET_CONFIGURATION, SET_INTERFACE, CLEAR_FEATURE
    case 0x2102: case 0x2302: return 0; // SOFT_RESET
    case 0xA101: out[0] = 0x18; return 1; // GET_PORT_STATUS: selected, paper in, no error
    case 0xA100: { // GET_DEVICE_ID
        int n = 2 + sprintf((char *)out + 2, "MFG:Virtual Bill;CMD:%s;MDL:Virtual Bill Printer %d;CLS:PRINTER;",
                            g_profile.paper == PAPER_LABEL ? "TSPL" : "ESC/POS", g_usbSlot);
        out[0] = n >> 8;
        out[1] = n;
        return n;
    }
    }
    return -1;
}

static void EndUsbJob(UsbLink *u) {
    if (u->job == INVALID_SOCKET) return;
    shutdown(u->job, SD_SEND);
    for (;;) { // closing earlier would throw away what the printer has not read yet
        fd_set r;
        FD_ZERO(&r);
        FD_SET(u->job, &r);
        if (select((int)u->job + 1, &r, NULL, NULL, NULL) < 0 || recv(u->job, (char *)u->buf, sizeof u->buf, 0) <= 0) break;
    }
    closesocket(u->job);
    u->job = INVALID_SOCKET;
    u->replyLen = 0;
}

// Keeps the answers of the printer until the driver asks. Like a real one it drops what nobody reads.
static void ReadUsbJob(UsbLink *u) {
    int k = recv(u->job, (char *)u->buf, sizeof u->buf, 0);
    if (k <= 0) return;
    k = min(k, (int)sizeof u->reply - u->replyLen);
    memcpy(u->reply + u->replyLen, u->buf, k);
    u->replyLen += k;
}

static void PrintUsbData(UsbLink *u, const BYTE *data, int n) {
    if (u->job == INVALID_SOCKET) {
        SOCKET pair[2];
        if (!SocketPair(pair)) return;
        if (!StartJob(pair[1], "USB", TRUE)) { closesocket(pair[0]); return; }
        u->job = pair[0];
    }
    while (n > 0) {
        fd_set r, w;
        FD_ZERO(&r); FD_ZERO(&w);
        FD_SET(u->job, &r); FD_SET(u->job, &w);
        if (select((int)u->job + 1, &r, &w, NULL, NULL) < 0) return;
        if (FD_ISSET(u->job, &r)) ReadUsbJob(u);
        if (!FD_ISSET(u->job, &w)) continue;
        int k = send(u->job, (const char *)data, n, MSG_NOSIGNAL);
        if (k > 0) { data += k; n -= k; }
        else if (!WOULD_BLOCK(SocketError())) return;
    }
    u->lastData = TickCount();
}

static BOOL AnswerReads(UsbLink *u) {
    while (u->pending && u->replyLen) {
        int n = min(u->replyLen, (int)min((int)u->room[0], (int)sizeof u->reply));
        if (!UsbData(u, u->seq[0], u->reply, n)) return FALSE;
        u->replyLen -= n;
        memmove(u->reply, u->reply + n, u->replyLen);
        u->pending--;
        memmove(u->seq, u->seq + 1, u->pending * sizeof *u->seq);
        memmove(u->room, u->room + 1, u->pending * sizeof *u->room);
    }
    return TRUE;
}

static BOOL UsbRequest(UsbLink *u) {
    BYTE h[48];
    if (!RecvAll(u->usb, h, sizeof h)) return FALSE;
    unsigned seq = Get32(h + 4), in = Get32(h + 12), endpoint = Get32(h + 16), length = Get32(h + 24);
    if (Get32(h) == 2) { // unlink: the driver gives up on a read
        unsigned victim = Get32(h + 20);
        int status = 0;
        for (int i = 0; i < u->pending; i++)
            if (u->seq[i] == victim) {
                status = -104; // ECONNRESET on Linux, on every system
                u->pending--;
                memmove(u->seq + i, u->seq + i + 1, (u->pending - i) * sizeof *u->seq);
                memmove(u->room + i, u->room + i + 1, (u->pending - i) * sizeof *u->room);
                break;
            }
        return UsbReply(u, 4, seq, status, NULL, 0, 0);
    }
    if (Get32(h) != 1 || length > 64 << 20) return FALSE;
    if (!in) {
        for (unsigned left = length; left;) {
            int k = min((int)left, sizeof u->buf);
            BYTE data[sizeof u->buf];
            if (!RecvAll(u->usb, data, k)) return FALSE;
            if (endpoint == 1) PrintUsbData(u, data, k);
            left -= k;
        }
    }
    if (endpoint == 0) {
        BYTE out[256];
        int n = UsbControl(h + 40, out);
        if (n < 0) return UsbDone(u, seq, -32, 0); // stall
        return in ? UsbData(u, seq, out, min(n, (int)length)) : UsbDone(u, seq, 0, length);
    }
    if (!in) return UsbDone(u, seq, endpoint == 1 ? 0 : -32, length);
    if (endpoint != 2 || u->pending == USB_MAX_PENDING || !length) return UsbDone(u, seq, length ? -32 : 0, 0);
    u->seq[u->pending] = seq;
    u->room[u->pending++] = length;
    return TRUE;
}

static void ServeUsb(SOCKET s) {
    UsbLink *u = calloc(1, sizeof *u);
    if (!u) return;
    u->usb = s;
    u->job = INVALID_SOCKET;
    for (;;) {
        fd_set r;
        struct timeval tick = {0, 100000};
        BOOL job = u->job != INVALID_SOCKET;
        FD_ZERO(&r);
        FD_SET(s, &r);
        if (job) FD_SET(u->job, &r);
        if (select((int)(job && u->job > s ? u->job : s) + 1, &r, NULL, NULL, job ? &tick : NULL) < 0) break;
        if (job && FD_ISSET(u->job, &r)) ReadUsbJob(u);
        if (FD_ISSET(s, &r) && !UsbRequest(u)) break;
        if (!AnswerReads(u)) break;
        if (u->job != INVALID_SOCKET && TickCount() - u->lastData > g_usbIdle) EndUsbJob(u);
    }
    EndUsbJob(u);
    free(u);
}

static void UsbClientThread(void *arg) {
    SOCKET s = (SOCKET)(intptr_t)arg;
    BYTE head[8], bus[32], d[12 + 312 + 4] = {0x01, 0x11};
    int on = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&on, sizeof on);
    if (!RecvAll(s, head, sizeof head)) { closesocket(s); return; }
    int list = head[2] == 0x80 && head[3] == 0x05, import = head[2] == 0x80 && head[3] == 0x03;
    if ((import && !RecvAll(s, bus, sizeof bus)) || (!list && !import)) { closesocket(s); return; }
    d[3] = list ? 5 : 3;
    BYTE *p = d + 8;
    if (list) { Put32(p, 1); p += 4; } // one device
    strcpy((char *)p, "/sys/devices/virtual-bill/usb1/" USB_BUS_ID);
    strcpy((char *)p + 256, USB_BUS_ID);
    Put32(p + 288, 1); // bus, device, high speed
    Put32(p + 292, 1);
    Put32(p + 296, 3);
    memcpy(p + 300, "\x05\x25\xA4\xA8\x01\x00\0\0\0\x01\x01\x01", 12);
    p += 312;
    if (list) { memcpy(p, "\x07\x01\x02", 3); p += 4; }
    else {
        BOOL ok = FALSE;
        EnterCriticalSection(&g_billLock);
        if (g_usbLink == INVALID_SOCKET && g_usbListener != INVALID_SOCKET && !memcmp(bus, USB_BUS_ID, sizeof USB_BUS_ID)) {
            g_usbLink = s;
            g_usbState = USB_PLUGGED;
            ok = TRUE;
        }
        LeaveCriticalSection(&g_billLock);
        if (ok) {
            if (SendAll(s, d, (int)(p - d))) ServeUsb(s);
            EnterCriticalSection(&g_billLock);
            g_usbLink = INVALID_SOCKET;
            if (g_usbState == USB_PLUGGED) g_usbState = USB_FAILED; // unplugged by the user
            closesocket(s); // inside the lock, StopUsb() may be using it
            LeaveCriticalSection(&g_billLock);
            return;
        }
        Put32(d + 4, 1); // busy or unknown
        p = d + 8;
    }
    SendAll(s, d, (int)(p - d));
    closesocket(s);
}

static void UsbAcceptThread(void *arg) {
    SOCKET ls = (SOCKET)(intptr_t)arg, s;
    while ((s = accept(ls, NULL, NULL)) != INVALID_SOCKET)
        if (!StartThread(UsbClientThread, (void *)(intptr_t)s)) closesocket(s);
}

static void AttachThread(void *arg) {
    int slot = (int)(intptr_t)arg;
    BOOL ok = AttachUsb(USB_PORT(slot), USB_BUS_ID);
    EnterCriticalSection(&g_billLock);
    if (!ok && g_usbState == USB_CONNECTING) g_usbState = USB_FAILED;
    LeaveCriticalSection(&g_billLock);
}

static void StopUsb(void) {
    EnterCriticalSection(&g_billLock);
    SOCKET ls = g_usbListener;
    g_usbListener = INVALID_SOCKET;
    g_usbState = USB_OFF;
    if (g_usbLink != INVALID_SOCKET) shutdown(g_usbLink, SD_BOTH);
    LeaveCriticalSection(&g_billLock);
    if (ls != INVALID_SOCKET) { shutdown(ls, SD_BOTH); closesocket(ls); }
}

// Only this computer can reach the device. Returns FALSE if it cannot be offered at all.
static BOOL OfferUsb(int slot) {
    SOCKET ls;
    if (OpenListener(USB_PORT(slot), INADDR_LOOPBACK, &ls)) return FALSE;
    g_usbSlot = slot;
    g_usbListener = ls;
    if (StartThread(UsbAcceptThread, (void *)(intptr_t)ls)) return TRUE;
    StopUsb();
    return FALSE;
}

static void StartUsb(int slot) {
    if (!HasUsbDriver()) { g_usbState = USB_NO_DRIVER; return; }
    g_usbState = USB_CONNECTING;
    if (!OfferUsb(slot) || !StartThread(AttachThread, (void *)(intptr_t)slot)) g_usbState = USB_FAILED;
}
