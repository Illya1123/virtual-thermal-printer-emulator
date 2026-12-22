// Giấy: danh sách bill, mỗi bill là ảnh 1 bit dài dần theo số hàng đã in.
#include "printer/printer.h"

CRITICAL_SECTION g_billLock; // bảo vệ g_bills và nội dung các Bill
Bill *g_bills;           // mới nhất đứng đầu
HWND g_notifyWindow;
volatile LONG g_notifyPending;
static int g_billCount;

static void NotifyUi(void) {
    if (g_notifyWindow && !InterlockedExchange(&g_notifyPending, 1)) PostMessageW(g_notifyWindow, WM_APP, 0, 0);
}

static void FreeBill(Bill *b) { free(b->bits); free(b); }

// Gọi khi đang giữ g_lock.
static void EndBill(Printer *prn) {
    if (!prn->bill) return;
    prn->bill->open = FALSE;
    if (prn->bill->dead) FreeBill(prn->bill);
    prn->bill = NULL;
}

// Gọi khi đang giữ g_lock. keep = số bill mới nhất giữ lại.
void TrimBills(int keep) {
    Bill **pp = &g_bills;
    while (*pp && keep-- > 0) pp = &(*pp)->next;
    Bill *b = *pp;
    *pp = NULL;
    while (b) {
        Bill *n = b->next;
        if (b->open) b->dead = TRUE; else FreeBill(b);
        b = n;
    }
}

static BOOL GrowBill(Bill *b, int rows) {
    if (b->rows + rows > b->capacity) {
        int cap = max(b->capacity * 2, b->rows + rows + 1000);
        BYTE *q = realloc(b->bits, (size_t)cap * ROW_BYTES);
        if (!q) return FALSE;
        b->bits = q;
        b->capacity = cap;
    }
    memset(b->bits + b->rows * ROW_BYTES, 0, rows * ROW_BYTES);
    return TRUE;
}

// Đẩy n hàng ra giấy; rows NULL = giấy trắng.
static void FeedRows(Printer *prn, const BYTE *rows, int n) {
    if (n <= 0) return;
    if (!rows) n = min(n, 2000);
    BOOL ink = FALSE;
    for (int i = 0; rows && !ink && i < n * ROW_BYTES; i++) ink = rows[i] != 0;
    EnterCriticalSection(&g_billLock);
    if (prn->bill && (prn->bill->dead || prn->bill->rows + n > MAX_BILL_ROWS)) EndBill(prn);
    if (!prn->bill && !ink) {
        prn->blankRows = min(prn->blankRows + n, 2000);
    } else {
        if (!prn->bill) {
            Bill *b = calloc(1, sizeof *b);
            if (!b || !GrowBill(b, prn->blankRows)) { free(b); goto out; }
            b->rows = prn->blankRows;
            b->open = TRUE;
            b->number = ++g_billCount;
            GetLocalTime(&b->time);
            strcpy(b->ip, prn->ip);
            b->next = g_bills;
            g_bills = prn->bill = b;
            prn->blankRows = 0;
            TrimBills(MAX_BILLS);
        }
        if (GrowBill(prn->bill, n)) {
            if (rows) memcpy(prn->bill->bits + prn->bill->rows * ROW_BYTES, rows, n * ROW_BYTES);
            prn->bill->rows += n;
        }
        NotifyUi();
    }
out:
    LeaveCriticalSection(&g_billLock);
}
