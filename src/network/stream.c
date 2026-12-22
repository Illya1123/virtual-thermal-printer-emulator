// Byte stream of one connection. End of data jumps back to ClientThread.
#include "printer/printer.h"

static int ReadByte(Printer *prn) {
    if (prn->inPos == prn->inLen) {
        prn->inLen = recv(prn->sock, (char *)prn->inBuf, sizeof prn->inBuf, 0);
        prn->inPos = 0;
        if (prn->inLen <= 0) { prn->inLen = 0; longjmp(prn->eof, 1); }
    }
    return prn->inBuf[prn->inPos++];
}
static int ReadWord(Printer *prn) { int a = ReadByte(prn); return a | ReadByte(prn) << 8; }
// Some drivers leave this argument out; put the byte back if it starts another command.
static int ReadOptional(Printer *prn) {
    int c = ReadByte(prn);
    if (c == 0x1B || c == 0x1C || c == 0x1D) { prn->inPos--; return 0; }
    return c;
}
static void SkipBytes(Printer *prn, unsigned n) { while (n--) ReadByte(prn); }
static void Reply(Printer *prn, const void *d, int n) { send(prn->sock, d, n, MSG_NOSIGNAL); }
static void ReplyByte(Printer *prn, BYTE b) { Reply(prn, &b, 1); }
