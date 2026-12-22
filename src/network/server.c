// RAW print server. Every connection gets its own printer state.
#include "printer/printer.h"

static SOCKET g_listenSocket = INVALID_SOCKET;

static void ClientThread(void *arg) {
    Printer *prn = arg;
    prn->glyph = OpenGlyphCell();
    ResetPrinter(prn);
    if (prn->glyph && !setjmp(prn->eof))
        for (;;) {
            int c = ReadByte(prn);
            switch (c) {
            case 0x1B: EscCommand(prn); break;
            case 0x1D: GsCommand(prn); break;
            case 0x1C: FsCommand(prn); break;
            case 0x10: DleCommand(prn); break;
            case '\n': FlushLine(prn, prn->lineSpacing); break;
            case '\t': PrintTab(prn); break;
            default: if (c >= 32) PrintText(prn, c);
            }
        }
    CutPaper(prn); // closing the connection ends the bill, cut or not
    closesocket(prn->sock);
    if (prn->glyph) CloseGlyphCell(prn->glyph);
    free(prn->graphic);
    free(prn);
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
        Printer *prn = calloc(1, sizeof *prn);
        if (!prn) { closesocket(s); continue; }
        setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, (char *)&on, sizeof on);
        prn->sock = s;
        inet_ntop(AF_INET, &a.sin_addr, prn->ip, sizeof prn->ip);
        if (!StartThread(ClientThread, prn)) { closesocket(s); free(prn); }
    }
}

static int OpenListener(int port, SOCKET *out) {
    int on = 1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)};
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
    int e = OpenListener(port, &s);
    if (!e) closesocket(s);
    return e;
}

// Keeps the old port if the new one fails. Jobs in progress are not interrupted.
static int ListenOn(int port) {
    SOCKET s, old = g_listenSocket;
    int e = OpenListener(port, &s);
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
#ifdef _WIN32
    WSADATA wd;
    int e = WSAStartup(MAKEWORD(2, 2), &wd);
    if (e) return e;
#endif
    return ListenOn(port);
}
