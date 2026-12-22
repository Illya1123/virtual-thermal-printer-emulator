// Sends jobs over TCP and checks the resulting bills. Run with: build.bat test
#include "core/modules.h"
#undef NDEBUG
#include <assert.h>

static int g_testPort = 9199;
static SOCKET ConnectPrinter(void) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(g_testPort)};
#ifdef _WIN32
    DWORD to = 3000;
#else
    struct timeval to = {3, 0};
#endif
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);
    assert(!connect(s, (struct sockaddr *)&a, sizeof a));
    return s;
}
#define SEND(s, lit) send(s, lit, sizeof(lit) - 1, 0)

// The printer closes its side once everything is printed.
static void FinishJob(SOCKET s) {
    char c;
    shutdown(s, SD_SEND);
    assert(recv(s, &c, 1, 0) == 0);
    closesocket(s);
}

static void Print(const char *job, int n) {
    SOCKET s = ConnectPrinter();
    send(s, job, n, 0);
    FinishJob(s);
}
#define PRINT(lit) Print(lit, sizeof(lit) - 1)

static BOOL Dot(const Bill *b, int x, int y) { return b->bits[y * ROW_BYTES + (x >> 3)] >> (7 - (x & 7)) & 1; }

static int CountDots(const Bill *b) {
    int n = 0;
    for (int y = 0; y < b->rows; y++) for (int x = 0; x < b->dots; x++) n += Dot(b, x, y);
    return n;
}

static void TestReceipts(void) {
    g_profile.paper = PAPER_58MM; // 32 columns, the 33rd wraps
    PRINT("12345678901234567890123456789012");
    assert(g_bills->dots == DOTS_58MM && g_bills->rows == 30);
    PRINT("123456789012345678901234567890123");
    assert(g_bills->rows == 60);
    g_profile.paper = PAPER_80MM;

    assert(DecodeText(CP_TCVN3, "\xb8", 1) == 0xE1 && DecodeText(CP_TCVN3, "\xae", 1) == 0x111);
    assert(DecodeText(CP_TCVN3_CAPITALS, "\xb8", 1) == 0xC1 && DecodeText(CP_TCVN3_CAPITALS, "\xae", 1) == 0x110);
    assert(DecodeText(CP_TCVN3_CAPITALS, "\xad", 1) == 0x1AF && DecodeText(CP_TCVN3, "A", 1) == L'A');

    static const struct { int type; const char *data, *hri; } codes[] = {
        {1, "123456", "01234565"}, {1, "01234500006", "01234565"}, {6, "A40156B", "A40156B"}, {7, "TEST93", "TEST93"}};
    for (int i = 0; i < 4; i++) {
        Runs r = {.n = 0};
        char hri[600];
        assert(EncodeBarcode(&r, codes[i].type, codes[i].data, (int)strlen(codes[i].data), 2, hri));
        if (i != 1) assert(!strcmp(hri, codes[i].hri));
    }
    Runs r = {.n = 0};
    char hri[600];
    assert(!EncodeBarcode(&r, 6, "40156", 5, 2, hri)); // no start and stop
    PRINT("\x1d(k\x08\x00\x30P0hello\x1d(k\x03\x00\x30Q0");
    assert(g_bills->rows > 20 && CountDots(g_bills) > 500);
}

static void TestLogos(void) { // needs open settings
    PRINT("\x1cq\x01\x01\x00\x01\x00\xff\0\0\0\0\0\0\x80");
    while (g_logos) DropLogos(0, INT_MAX);
    LoadLogos(); // as after a restart
    PRINT("\x1cp\x01\x00");
    assert(g_bills->rows == 8 && g_bills->bits[0] == 0x81 && g_bills->bits[7 * ROW_BYTES] == 0x80);
    PRINT("\x1d(L\x0c\x00\x30\x43\x30" "AB\x01\x08\x00\x01\x00\x31\x55\x1d(L\x06\x00\x30\x45" "AB\x02\x01");
    assert(g_bills->rows == 1 && g_bills->bits[0] == 0x33 && g_bills->bits[1] == 0x33);
    PRINT("\x1d*\x01\x01\x80\0\0\0\0\0\0\0\x1d/\x00");
    assert(g_bills->rows == 8 && g_bills->bits[0] == 0x80);
    DeleteLogos(0, INT_MAX);
    remove("build/logos-0.bin");
}

static void TestLabels(void) {
    BYTE r[4];
    g_profile.paper = PAPER_LABEL;
    TrimBills(0);
    SOCKET s = ConnectPrinter();
    SEND(s, "\x1b!?");
    assert(recv(s, (char *)r, 4, 0) == 1 && !r[0]);
    SEND(s, "SIZE 40 mm,30 mm\r\nGAP 2 mm,0\r\nCLS\r\nBAR 8,16,4,2\r\nBITMAP 80,0,1,2,0,\x7f\n\r\nPRINT 1,2\r\n");
    FinishJob(s);
    assert(g_bills && g_bills->next && !g_bills->next->next);
    assert(g_bills->dots == 320 && g_bills->rows == 240);
    assert(Dot(g_bills, 8, 16) && Dot(g_bills, 11, 17) && !Dot(g_bills, 12, 16) && Dot(g_bills, 80, 0));
    assert(CountDots(g_bills) == 8 + 1 + 6); // the 2nd bitmap byte is a line feed, 0x0a
    PRINT("CLS\nTEXT 100,50,\"3\",0,1,1,\"a,\\[\"]b\"\nBARCODE 10,100,\"128\",50,1,0,2,2,\"12345\"\nQRCODE 10,200,L,4,A,0,\"x\"\nPRINT 1\n");
    assert(g_bills->dots == DOTS_80MM && CountDots(g_bills) > 2000);
    g_profile.paper = PAPER_80MM;
}

static void TestPng(void) {
    static const BYTE bits[2 * ROW_BYTES] = {0x80};
    BYTE head[33];
    FILE *f = fopen("build/test.png", "wb");
    assert(f && WritePng(f, bits, ROW_BYTES, DOTS_58MM, 2) && (f = fopen("build/test.png", "rb")));
    assert(fread(head, 1, 33, f) == 33 && !memcmp(head, "\x89PNG", 4));
    assert((head[18] << 8 | head[19]) == DOTS_58MM + 32 && head[23] == 34);
    fclose(f);
    remove("build/test.png");
    WCHAR name[NAME_CHARS];
    FolderName(L"../a:b. ", name);
    assert(!wcscmp(name, L".._a_b"));
}

static void TestLanguages(void) { // needs open settings
    for (int l = 0; l < LANGUAGE_COUNT; l++)
        for (int id = 0; id < TEXT_COUNT; id++) {
            const WCHAR *a = g_languages[0].text[id], *b = g_languages[l].text[id];
            assert(b);
            for (;;) { // same % arguments in the same order
                a = wcschr(a, L'%'); b = wcschr(b, L'%');
                assert(!a == !b);
                if (!a) break;
                size_t n = wcscspn(a, L"ds") + 1;
                assert(!wcsncmp(a, b, n));
                a += n; b += n;
            }
        }
    WriteSetting(L"app", L"language", L"vi");
    assert(LoadLanguage() && !LoadLanguage() && !wcscmp(T(Cancel), L"Hủy"));
    WriteSetting(L"app", L"language", L"xx");
    assert(LoadLanguage() && !wcscmp(T(Cancel), L"Cancel"));
}

static void TestFolder(void) { // needs open settings
    WCHAR here[PATH_CHARS];
#ifdef _WIN32
    GetFullPathNameW(L"build\\saved", PATH_CHARS, here, NULL);
#else
    char *path = g_canonicalize_filename("build/saved", NULL);
    FromUtf8(path, here, PATH_CHARS);
    g_free(path);
#endif
    wcscpy(g_profile.name, L"Shop");
    WriteSetting(L"app", L"folder", here);
    TrimBills(0);
    PRINT("A\n");
    assert(SaveBills() && g_bills->saved);
    FILE *f = CreatePicture(L"Shop", L"probe");
    assert(f && !fclose(f) && !remove("build/saved/Shop/probe"));
    WriteSetting(L"app", L"folder", L"");
}

static BOOL Refused(void) {
    char c;
    SOCKET s = ConnectPrinter();
    SEND(s, "\x10\x04\x01");
    int n = recv(s, &c, 1, 0);
    closesocket(s);
    return n <= 0;
}

static void TestAllow(void) {
    char bad[64];
    unsigned net, mask;
    assert(ParseRule("192.168.1.7/24", &net, &mask) == RULE_NET && net == inet_addr("192.168.1.0") && mask == inet_addr("255.255.255.0"));
    assert(ParseRule("0.0.0.0/0", &net, &mask) == RULE_NET && !mask);
    assert(ParseRule("POS-01", &net, &mask) == RULE_HOST && ParseRule("Driver", &net, &mask) == RULE_DRIVER);
    assert(CheckRules(L"", bad) && CheckRules(L" 10.0.0.1; pos.local,driver ", bad));
    assert(!CheckRules(L"10.0.0.1, 192.168.1.300", bad) && !strcmp(bad, "192.168.1.300"));
    assert(!CheckRules(L"10.0.0.0/33", bad) && !CheckRules(L"10.0.0.0/", bad) && !CheckRules(L"m\u00e1y", bad));
    static const struct { const WCHAR *list; BOOL refused; } cases[] = {
        {L"", FALSE}, {L"127.0.0.1", FALSE}, {L"10.9.8.7, 127.0.0.0/8", FALSE}, {L"localhost", FALSE},
        {L"10.9.8.7", TRUE}, {L"10.0.0.0/8", TRUE}, {L"driver", TRUE}}; // this test is not the spooler
    for (int i = 0; i < (int)ARRAYSIZE(cases); i++) {
        wcscpy(g_profile.allow, cases[i].list);
        g_blockedIp[0] = 0;
        assert(Refused() == cases[i].refused && !strcmp(g_blockedIp, cases[i].refused ? "127.0.0.1" : ""));
    }
    g_profile.allow[0] = 0;
}

static void UsbSubmit(SOCKET s, unsigned seq, int in, int endpoint, const char *setup, const void *data, int n) {
    BYTE h[48] = {0};
    Put32(h, 1); Put32(h + 4, seq); Put32(h + 8, 1 << 16 | 1); Put32(h + 12, in); Put32(h + 16, endpoint); Put32(h + 24, n);
    if (setup) memcpy(h + 40, setup, 8);
    assert(SendAll(s, h, 48) && (in || SendAll(s, data, n)));
}
static int UsbResult(SOCKET s, unsigned seq, BYTE *data, int *length) { // returns the status
    BYTE h[48];
    assert(RecvAll(s, h, 48) && Get32(h + 4) == seq);
    *length = Get32(h) == 3 ? Get32(h + 24) : 0;
    if (data) assert(*length <= 256 && RecvAll(s, data, *length));
    return Get32(h + 20);
}

static SOCKET ConnectUsb(void) {
    int old = g_testPort;
    g_testPort = USB_PORT(99);
    SOCKET s = ConnectPrinter();
    g_testPort = old;
    return s;
}

static void TestUsb(void) {
    static BYTE d[4096];
    int n;
    g_usbIdle = 300;
    assert(OfferUsb(99));
    SOCKET s = ConnectUsb();
    SEND(s, "\x01\x11\x80\x05\0\0\0\0");
    assert(RecvAll(s, d, 12 + 312 + 4) && d[3] == 5 && d[11] == 1 && d[12 + 312] == 7);
    closesocket(s);
    s = ConnectUsb();
    memcpy(d, "\x01\x11\x80\x03\0\0\0\0" "1-1", 12);
    memset(d + 12, 0, 28);
    assert(SendAll(s, d, 40) && RecvAll(s, d, 320) && !Get32(d + 4) && !strcmp((char *)d + 264, "1-1"));
    SOCKET second = ConnectUsb(); // it can only be plugged in once
    memcpy(d, "\x01\x11\x80\x03\0\0\0\0" "1-1\0", 13);
    assert(SendAll(second, d, 40) && RecvAll(second, d, 8) && Get32(d + 4));
    closesocket(second);

    UsbSubmit(s, 1, 1, 0, "\x80\x06\x00\x02\0\0\x09\0", NULL, 9);
    assert(!UsbResult(s, 1, d, &n) && n == 9 && d[2] == 32);
    UsbSubmit(s, 2, 1, 0, "\xa1\0\0\0\0\0\xff\0", NULL, 255);
    assert(!UsbResult(s, 2, d, &n) && (d[0] << 8 | d[1]) == n && !memcmp(d + 2, "MFG:", 4));
    UsbSubmit(s, 3, 1, 0, "\x80\x06\xee\x03\0\0\x12\0", NULL, 18);
    assert(UsbResult(s, 3, d, &n) == -32);

    TrimBills(0);
    UsbSubmit(s, 4, 1, 2, NULL, NULL, 64); // reads wait for an answer
    UsbSubmit(s, 5, 1, 2, NULL, NULL, 64);
    UsbSubmit(s, 6, 0, 1, NULL, "\x1b@A\n\x10\x04\x01", 7);
    int status = UsbResult(s, 6, NULL, &n);
    assert(!status && n == 7);
    assert(!UsbResult(s, 4, d, &n) && n == 1 && d[0] == 0x16);
    BYTE unlink[48] = {0};
    Put32(unlink, 2); Put32(unlink + 4, 7); Put32(unlink + 20, 5);
    assert(SendAll(s, unlink, 48) && UsbResult(s, 7, NULL, &n) == -104);
    memset(d, '\n', sizeof d); // more status requests than anyone reads
    for (int i = 0; i < 1200; i++) memcpy(d + 3 * i, "\x10\x04\x01", 3);
    for (int i = 8; i < 12; i++) { UsbSubmit(s, i, 0, 1, NULL, d, 3600); assert(!UsbResult(s, i, NULL, &n)); }
    assert(g_bills && g_bills->open && !strcmp(g_bills->ip, "USB"));
    unsigned start = TickCount();
    while (g_bills->open) assert(TickCount() - start < 3000); // finished by the pause
    assert(!g_bills->next && g_bills->rows == 30);
    StopUsb();
    assert(!RecvAll(s, d, 1));
    closesocket(s);
}

static void Fuzz(void) {
    static char junk[4000];
    for (int k = 0; k < 200; k++) {
        for (int i = 0; i < 4000; i++) junk[i] = rand() % 3 ? rand() : "\x1b\x1d\x1c\x10(kLv*q0C"[rand() % 12];
        SOCKET s = ConnectPrinter();
        send(s, junk, sizeof junk, 0);
        shutdown(s, SD_SEND);
        while (recv(s, junk, sizeof junk, 0) > 0) {}
        closesocket(s);
    }
}

static void FuzzLabels(void) {
    static const char *names[] = {"SIZE", "TEXT", "BARCODE", "QRCODE", "PDF417", "BITMAP", "BAR", "BOX", "REVERSE", "REFERENCE", "CODEPAGE", "PRINT"};
    static const char *values[] = {"0", "-5", "99999999999", "8", "\"128\"", "\"3\"", "\"", "\"\\[\"]", "90", "270", "mm", "\"A1\"", "", "2"};
    char job[4000];
    g_profile.paper = PAPER_LABEL;
    for (int k = 0; k < 100; k++) {
        int n = 0;
        while (n < 3800) {
            n += sprintf(job + n, "%s ", names[rand() % 12]);
            for (int i = rand() % 11; i > 0; i--) n += sprintf(job + n, "%s,", values[rand() % 14]);
            n += sprintf(job + n, "\n");
        }
        SOCKET s = ConnectPrinter();
        send(s, job, n, 0);
        shutdown(s, SD_SEND);
        while (recv(s, job, sizeof job, 0) > 0) {}
        closesocket(s);
    }
    g_profile.paper = PAPER_80MM;
}

int main(int argc, char **argv) {
    BYTE r[16];
    assert(!StartServer(9199));

    if (argc >= 3) { // print-test job.prn outdir [80|58|1]: render a job to .png
        static char buf[65536];
        g_profile.paper = argc > 3 ? atoi(argv[3]) : PAPER_80MM;
        SOCKET s = ConnectPrinter();
        FILE *f = fopen(argv[1], "rb");
        assert(f);
        for (int n; (n = fread(buf, 1, sizeof buf, f)) > 0;) send(s, buf, n, 0);
        shutdown(s, SD_SEND);
        while (recv(s, buf, sizeof buf, 0) > 0) {}
        for (Bill *b = g_bills; b; b = b->next) {
            char path[600];
            snprintf(path, sizeof path, "%s/bill%d.png", argv[2], b->number);
            FILE *o = fopen(path, "wb");
            assert(o && WritePng(o, b->bits, ROW_BYTES, b->dots, b->rows));
            printf("%s %d rows\n", path, b->rows);
        }
        return 0;
    }

    SOCKET s = ConnectPrinter(); // status
    SEND(s, "\x10\x04\x01");
    assert(recv(s, (char *)r, 16, 0) == 1 && r[0] == 0x16);
    SEND(s, "\x10\x04\x04");
    assert(recv(s, (char *)r, 16, 0) == 1 && r[0] == 0x12);
    FinishJob(s);
    assert(!g_bills); // a status query is not a bill

    s = ConnectPrinter(); // two bills on one connection, trailing feed is not a third
    SEND(s, "\x1b@A\n\x1dV\x42\x0a" "B\n\x1dV\x00\n\n\n");
    FinishJob(s);
    assert(g_bills && g_bills->next && !g_bills->next->next);
    assert(g_bills->rows == 30 && g_bills->next->rows == 40);

    s = ConnectPrinter(); // centered 16x2 raster
    SEND(s, "\x1b" "a1\x1dv0\x00\x02\x00\x02\x00\x80\x01\xff\xff");
    FinishJob(s);
    assert(g_bills->rows == 2 && g_bills->bits[35] == 0x80 && g_bills->bits[36] == 0x01);
    assert(g_bills->bits[ROW_BYTES + 35] == 0xff && g_bills->bits[ROW_BYTES + 34] == 0);

    s = ConnectPrinter(); // ESC * 24 dot
    SEND(s, "\x1b" "3\x18\x1b*\x21\x01\x00\x80\x00\x01\n");
    FinishJob(s);
    assert(g_bills->rows == 24 && g_bills->bits[0] == 0x80 && g_bills->bits[23 * ROW_BYTES] == 0x80);

    s = ConnectPrinter(); // GS ( L store, then print
    SEND(s, "\x1d(L\x0b\x00\x30\x70\x30\x01\x01\x31\x08\x00\x01\x00\xaa\x1d(L\x02\x00\x30\x32");
    FinishJob(s);
    assert(g_bills->rows == 1 && g_bills->bits[0] == 0xaa);

    s = ConnectPrinter(); // CPP-3100 driver job: no gaps, no stray text
    SEND(s, "\x1b@\x1dUB\x02\x1dv0\x00\x01\x00\x02\x00\xff\xff\x1bJ\x02\x1dv0\x00\x01\x00\x01\x00\xff\x1bJ\x01\x1dS\x1br\x1dT");
    FinishJob(s);
    assert(g_bills->rows == 3 && g_bills->bits[2 * ROW_BYTES] == 0xff);

    s = ConnectPrinter(); // arguments must be read once: ESC $ 24, GS h 5, GS w 2
    SEND(s, "\x1b$\x18\x00\xdb\n\x1dh\x05\x1dw\x02\n");
    FinishJob(s);
    assert(g_bills->rows == 60 && !g_bills->bits[12 * ROW_BYTES] && g_bills->bits[12 * ROW_BYTES + 3]);

    s = ConnectPrinter(); // 48 columns, the 49th wraps
    for (int i = 0; i < 49; i++) SEND(s, "X");
    FinishJob(s);
    assert(g_bills->rows == 60);

    s = ConnectPrinter(); // clearing mid-job keeps the rest as a new bill
    SEND(s, "A\n\x10\x04\x01");
    assert(recv(s, (char *)r, 16, 0) == 1);
    EnterCriticalSection(&g_billLock); TrimBills(0); LeaveCriticalSection(&g_billLock);
    SEND(s, "B\n");
    FinishJob(s);
    assert(g_bills && !g_bills->next && g_bills->rows == 30);

    s = ConnectPrinter(); // an uncut bill stays in the slot
    SEND(s, "C\n\x1dV\x00" "D\n\x10\x04\x01");
    assert(recv(s, (char *)r, 16, 0) == 1);
    int steps = 0;
    while (AnimatePaper()) {
        assert(++steps < 1000);
        assert(!g_bills->shown || g_bills->next->lift == LIFT_FULL); // first sheet leaves before the next starts
    }
    assert(g_bills->open && g_bills->shown == g_bills->rows && !g_bills->lift);
    FinishJob(s);
    while (AnimatePaper()) {}
    for (Bill *b = g_bills; b; b = b->next) assert(b->shown == b->rows && b->lift == LIFT_FULL);

    // profiles
    const char *ini = "build/test-profiles.ini";
    WCHAR err[200];
    remove(ini);
    assert(OpenSettings(ini));
    Profile own = {0, 9197, PAPER_80MM, L"  Bếp & \"quầy\" ế  ", L"", FALSE}, clone, loaded;
    wcscpy(own.allow, L"10.0.0.1,300.1.1.1");
    assert(!SaveProfile(&own, NULL, err, 200));
    wcscpy(own.allow, L"10.0.0.1, POS-01");
    own.usb = TRUE;
    assert(SaveProfile(&own, NULL, err, 200) && own.slot == 1);
    assert(LoadProfile(1, &loaded) && loaded.port == 9197 && !wcscmp(loaded.name, L"Bếp & \"quầy\" ế"));
    assert(loaded.usb && !wcscmp(loaded.allow, L"10.0.0.1, POS-01"));
    SuggestClone(&own, &clone);
    assert(!clone.usb && !wcscmp(clone.allow, own.allow));
    assert(clone.port == 9198 && wcscmp(clone.name, own.name));
    clone.port = 9197;
    assert(!SaveProfile(&clone, &own, err, 200)); // port of another profile
    clone.port = 9199;
    assert(!SaveProfile(&clone, &own, err, 200)); // port in use
    clone.port = 9198;
    wcscpy(clone.name, own.name);
    assert(!SaveProfile(&clone, &own, err, 200)); // duplicate name
    wcscpy(clone.name, L"Bar");
    assert(SaveProfile(&clone, &own, err, 200) && clone.slot == 2);
    assert(!ListenOn(9197));
    own.port = 9197;
    Profile moved = own;
    moved.port = 9198;
    assert(!SaveProfile(&moved, &own, err, 200)); // port of the clone
    moved.port = 9199;
    assert(SaveProfile(&moved, &own, err, 200));
    assert(!ProbePort(9197) && ProbePort(9199)); // old port released, new one open
    s = ConnectPrinter();
    SEND(s, "E\n");
    FinishJob(s);
    assert(g_bills->rows == 30);
    assert(DeleteProfile(2) && !LoadProfile(2, &loaded));
    remove(ini);

    TestLanguages();
    TestReceipts();
    TestLogos();
    TestLabels();
    TestPng();
    TestFolder();
    TestAllow();
    TestUsb();
    srand(1); // garbage must not crash it
    Fuzz();
    FuzzLabels();
    DeleteLogos(0, INT_MAX);
    remove("build/logos-0.bin");
    puts("OK");
    return 0;
}
