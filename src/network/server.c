// RAW print server. Every connection gets its own printer state.
#include "printer/printer.h"

static SOCKET g_listenSocket = INVALID_SOCKET;

static void ClientThread(void *arg) {
    Printer *prn = arg;
    WCHAR allow[ALLOW_CHARS];
    EnterCriticalSection(&g_billLock);
    wcscpy(allow, g_profile.allow);
    LeaveCriticalSection(&g_billLock);
    if (!prn->usb && !IsAllowed(allow, prn->sock)) {
        EnterCriticalSection(&g_billLock);
        strcpy(g_blockedIp, prn->ip);
        g_blockedAt = TickCount();
        LeaveCriticalSection(&g_billLock);
        closesocket(prn->sock);
        free(prn);
        return;
    }
    prn->glyph = OpenGlyphCell();
    prn->paperDots = g_profile.paper == PAPER_58MM ? DOTS_58MM : DOTS_80MM;
    ResetPrinter(prn);
    Label *label = g_profile.paper == PAPER_LABEL ? calloc(1, sizeof *label) : NULL;
    if (label) ResizeLabel(label, DOTS_80MM, 50 * DOTS_PER_MM);
    if (prn->glyph && !setjmp(prn->eof)) {
        if (!label) RunReceiptPrinter(prn);
        else if (label->bits) RunLabelPrinter(prn, label);
    }
    CutPaper(prn); // closing the connection ends the bill, cut or not
    closesocket(prn->sock);
    if (prn->glyph) CloseGlyphCell(prn->glyph);
    if (label) free(label->bits);
    free(label);
    free(prn->graphic);
    free(prn);
}

// Takes over the socket.
static BOOL StartJob(SOCKET s, const char *from, BOOL usb) {
    Printer *prn = calloc(1, sizeof *prn);
    if (prn) {
        prn->sock = s;
        prn->usb = usb;
        strcpy(prn->ip, from);
        if (StartThread(ClientThread, prn)) return TRUE;
    }
    free(prn);
    closesocket(s);
    return FALSE;
}

static void AcceptThread(void *arg) {
    SOCKET ls = (SOCKET)(intptr_t)arg;
    for (;;) {
        struct sockaddr_in a;
        socklen_t len = sizeof a;
        int on = 1;
        SOCKET s = accept(ls, (struct sockaddr *)&a, &len);
        if (s == INVALID_SOCKET) {
            if (g_listenSocket != ls) return; // moved to another port
            struct timespec pause = {0, 100000000};
            nanosleep(&pause, NULL);
            continue;
        }
        char ip[46] = "";
        setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, (char *)&on, sizeof on);
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
        StartJob(s, ip, FALSE);
    }
}

static int OpenListener(int port, unsigned address, SOCKET *out) {
    int on = 1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)};
    a.sin_addr.s_addr = htonl(address);
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) return SocketError();
    setsockopt(s, SOL_SOCKET, PORT_OPTION, (char *)&on, sizeof on);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, SOMAXCONN)) {
        int e = SocketError();
        closesocket(s);
        return e;
    }
    *out = s;
    return 0;
}

// These return 0 or a socket error.
static int ProbePort(int port) {
    SOCKET s;
    int e = OpenListener(port, INADDR_ANY, &s);
    if (!e) closesocket(s);
    return e;
}

// Keeps the old port if the new one fails. Jobs in progress are not interrupted.
static int ListenOn(int port) {
    SOCKET s, old = g_listenSocket;
    int e = OpenListener(port, INADDR_ANY, &s);
    if (e) return e;
    g_listenSocket = s;
    if (old != INVALID_SOCKET) {
        shutdown(old, SD_BOTH); // wakes accept() on Linux
        closesocket(old);
    }
    if (!StartThread(AcceptThread, (void *)(intptr_t)s)) {
        closesocket(s);
        g_listenSocket = INVALID_SOCKET;
        return -1;
    }
    return 0;
}

int StartServer(int port) {
    InitializeCriticalSection(&g_billLock);
    LoadLogos();
#ifdef _WIN32
    WSADATA wd;
    int e = WSAStartup(MAKEWORD(2, 2), &wd);
    if (e) return e;
#endif
    return ListenOn(port);
}
