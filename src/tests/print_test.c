// Tự kiểm tra: gửi lệnh qua TCP thật rồi soi bill. Chạy: build.bat test
#include "core/modules.h"
#undef NDEBUG
#include <assert.h>

static SOCKET ConnectPrinter(void) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(9199)};
    DWORD to = 3000;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);
    assert(!connect(s, (struct sockaddr *)&a, sizeof a));
    return s;
}
#define SEND(s, lit) send(s, lit, sizeof(lit) - 1, 0)

// Đóng chiều gửi và đợi máy in đóng lại = đã in xong.
static void FinishJob(SOCKET s) {
    char c;
    shutdown(s, SD_SEND);
    assert(recv(s, &c, 1, 0) == 0);
    closesocket(s);
}

static void SaveBmp(const Bill *b, const char *path) {
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi = {
        {sizeof(BITMAPINFOHEADER), PAPER_DOTS, -b->rows, 1, 1}, {{255, 255, 255, 0}, {0, 0, 0, 0}}};
    BITMAPFILEHEADER f = {0x4D42, sizeof f + sizeof bi + b->rows * ROW_BYTES, 0, 0, sizeof f + sizeof bi};
    FILE *o = fopen(path, "wb");
    assert(o);
    fwrite(&f, sizeof f, 1, o);
    fwrite(&bi, sizeof bi, 1, o);
    fwrite(b->bits, ROW_BYTES, b->rows, o);
    fclose(o);
}

int main(int argc, char **argv) {
    BYTE r[16];
    assert(!StartServer(9199));

    if (argc == 3) { // test.exe job.prn thumuc: đổi file in thành các ảnh .bmp
        static char buf[65536];
        SOCKET s = ConnectPrinter();
        FILE *f = fopen(argv[1], "rb");
        assert(f);
        for (int n; (n = fread(buf, 1, sizeof buf, f)) > 0;) send(s, buf, n, 0);
        shutdown(s, SD_SEND);
        while (recv(s, buf, sizeof buf, 0) > 0) {}
        for (Bill *b = g_bills; b; b = b->next) {
            char path[600];
            snprintf(path, sizeof path, "%s/bill%d.bmp", argv[2], b->number);
            SaveBmp(b, path);
            printf("%s %d hang\n", path, b->rows);
        }
        return 0;
    }

    SOCKET s = ConnectPrinter(); // trạng thái
    SEND(s, "\x10\x04\x01");
    assert(recv(s, (char *)r, 16, 0) == 1 && r[0] == 0x16);
    SEND(s, "\x10\x04\x04");
    assert(recv(s, (char *)r, 16, 0) == 1 && r[0] == 0x12);
    FinishJob(s);
    assert(!g_bills); // chỉ hỏi trạng thái thì không sinh bill

    s = ConnectPrinter(); // hai bill qua một kết nối, giấy trắng sau khi cắt không thành bill
    SEND(s, "\x1b@A\n\x1dV\x42\x0a" "B\n\x1dV\x00\n\n\n");
    FinishJob(s);
    assert(g_bills && g_bills->next && !g_bills->next->next);
    assert(g_bills->rows == 30 && g_bills->next->rows == 40);

    s = ConnectPrinter(); // raster 16x2 canh giữa
    SEND(s, "\x1b" "a1\x1dv0\x00\x02\x00\x02\x00\x80\x01\xff\xff");
    FinishJob(s);
    assert(g_bills->rows == 2 && g_bills->bits[35] == 0x80 && g_bills->bits[36] == 0x01);
    assert(g_bills->bits[ROW_BYTES + 35] == 0xff && g_bills->bits[ROW_BYTES + 34] == 0);

    s = ConnectPrinter(); // ESC * 24 dot
    SEND(s, "\x1b" "3\x18\x1b*\x21\x01\x00\x80\x00\x01\n");
    FinishJob(s);
    assert(g_bills->rows == 24 && g_bills->bits[0] == 0x80 && g_bills->bits[23 * ROW_BYTES] == 0x80);

    s = ConnectPrinter(); // GS ( L lưu rồi in
    SEND(s, "\x1d(L\x0b\x00\x30\x70\x30\x01\x01\x31\x08\x00\x01\x00\xaa\x1d(L\x02\x00\x30\x32");
    FinishJob(s);
    assert(g_bills->rows == 1 && g_bills->bits[0] == 0xaa);

    s = ConnectPrinter(); // chuỗi lệnh của driver CPP-3100: ảnh liền mạch, không lọt chữ rác
    SEND(s, "\x1b@\x1dUB\x02\x1dv0\x00\x01\x00\x02\x00\xff\xff\x1bJ\x02\x1dv0\x00\x01\x00\x01\x00\xff\x1bJ\x01\x1dS\x1br\x1dT");
    FinishJob(s);
    assert(g_bills->rows == 3 && g_bills->bits[2 * ROW_BYTES] == 0xff);

    s = ConnectPrinter(); // tham số chỉ được đọc một lần: ESC $ 24, GS h 5, GS w 2
    SEND(s, "\x1b$\x18\x00\xdb\n\x1dh\x05\x1dw\x02\n");
    FinishJob(s);
    assert(g_bills->rows == 60 && !g_bills->bits[12 * ROW_BYTES] && g_bills->bits[12 * ROW_BYTES + 3]);

    s = ConnectPrinter(); // 48 ký tự vừa một dòng, ký tự 49 xuống dòng
    for (int i = 0; i < 49; i++) SEND(s, "X");
    FinishJob(s);
    assert(g_bills->rows == 60);

    s = ConnectPrinter(); // xóa trong lúc đang in: phần sau thành bill mới, không mất
    SEND(s, "A\n\x10\x04\x01");
    assert(recv(s, (char *)r, 16, 0) == 1);
    EnterCriticalSection(&g_billLock); TrimBills(0); LeaveCriticalSection(&g_billLock);
    SEND(s, "B\n");
    FinishJob(s);
    assert(g_bills && !g_bills->next && g_bills->rows == 30);

    srand(1); // rác ngẫu nhiên không được làm sập
    for (int k = 0; k < 200; k++) {
        static char junk[4000];
        for (int i = 0; i < 4000; i++) junk[i] = rand() % 3 ? rand() : "\x1b\x1d\x1c\x10(kLv*"[rand() % 9];
        s = ConnectPrinter();
        send(s, junk, sizeof junk, 0);
        shutdown(s, SD_SEND);
        while (recv(s, junk, sizeof junk, 0) > 0) {}
        closesocket(s);
    }
    puts("OK");
    return 0;
}
