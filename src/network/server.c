// RAW print server. Every connection gets its own printer state.
#include "printer/printer.h"

static SOCKET g_listenSocket = INVALID_SOCKET;

static DWORD WINAPI ClientThread(void *arg) {
    Printer *prn = arg;
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
        {sizeof(BITMAPINFOHEADER), 96, -LINE_ROWS, 1, 1}, {{255, 255, 255, 0}, {0, 0, 0, 0}}};
    prn->dc = CreateCompatibleDC(NULL);
    prn->cellBitmap = CreateDIBSection(prn->dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, (void **)&prn->cellBits, NULL, 0);
    HGDIOBJ old = SelectObject(prn->dc, prn->cellBitmap);
    ResetPrinter(prn);
    if (prn->cellBits && !setjmp(prn->eof))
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
    SelectObject(prn->dc, old);
    DeleteDC(prn->dc);
    DeleteObject(prn->cellBitmap);
    if (prn->font) DeleteObject(prn->font);
    free(prn->graphic);
    free(prn);
    return 0;
}

static DWORD WINAPI AcceptThread(void *arg) {
    SOCKET ls = (SOCKET)arg;
    for (;;) {
        struct sockaddr_in a;
        int len = sizeof a, on = 1;
        SOCKET s = accept(ls, (struct sockaddr *)&a, &len);
        if (s == INVALID_SOCKET) {
            if (g_listenSocket != ls) return 0; // moved to another port
            Sleep(100);
            continue;
        }
        Printer *prn = calloc(1, sizeof *prn);
        if (!prn) { closesocket(s); continue; }
        setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, (char *)&on, sizeof on);
        prn->sock = s;
        inet_ntop(AF_INET, &a.sin_addr, prn->ip, sizeof prn->ip);
        HANDLE t = CreateThread(NULL, 0, ClientThread, prn, 0, NULL);
        if (t) CloseHandle(t); else { closesocket(s); free(prn); }
    }
}

static int OpenListener(int port, SOCKET *out) {
    int on = 1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)};
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) return WSAGetLastError();
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char *)&on, sizeof on);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, SOMAXCONN)) {
        int e = WSAGetLastError();
        closesocket(s);
        return e;
    }
    *out = s;
    return 0;
}

// These return 0 or a Winsock error.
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
    if (old != INVALID_SOCKET) closesocket(old);
    HANDLE t = CreateThread(NULL, 0, AcceptThread, (void *)s, 0, NULL);
    if (!t) {
        closesocket(s);
        g_listenSocket = INVALID_SOCKET;
        return WSAENOBUFS;
    }
    CloseHandle(t);
    return 0;
}

int StartServer(int port) {
    WSADATA wd;
    InitializeCriticalSection(&g_billLock);
    int e = WSAStartup(MAKEWORD(2, 2), &wd);
    return e ? e : ListenOn(port);
}
