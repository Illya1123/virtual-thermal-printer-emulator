// List of bills. Each is a 1-bit image that grows as rows are printed.
#include "printer/printer.h"

CRITICAL_SECTION g_billLock; // guards g_bills and everything in it
Bill *g_bills;           // newest first
static void (*g_onPaper)(void); // called from printer threads, once until g_paperPending is cleared
static int g_paperPending;
static int g_billCount;

static void NotifyUi(void) {
    if (g_onPaper && !__atomic_exchange_n(&g_paperPending, 1, __ATOMIC_ACQ_REL)) g_onPaper();
}

static void FreeBill(Bill *b) { free(b->bits); free(b); }

// Call with g_billLock held.
static void EndBill(Printer *prn) {
    if (!prn->bill) return;
    prn->bill->open = FALSE;
    if (prn->bill->dead) FreeBill(prn->bill);
    prn->bill = NULL;
}

// Call with g_billLock held. Keeps the newest bills.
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

// rows == NULL feeds blank paper.
static void FeedRows(Printer *prn, const BYTE *rows, int n) {
    if (n <= 0) return;
    if (!rows) n = min(n, 2000);
    int bytes = prn->paperDots / 8; // anything further right misses the paper
    BOOL ink = FALSE;
    for (int i = 0; rows && !ink && i < n * ROW_BYTES; i++) ink = i % ROW_BYTES < bytes && rows[i];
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
            b->dots = prn->paperDots;
            b->number = ++g_billCount;
            b->time = time(NULL);
            strcpy(b->ip, prn->ip);
            b->next = g_bills;
            g_bills = prn->bill = b;
            prn->blankRows = 0;
            TrimBills(MAX_BILLS);
        }
        if (GrowBill(prn->bill, n)) {
            for (int i = 0; rows && i < n; i++) memcpy(prn->bill->bits + (prn->bill->rows + i) * ROW_BYTES, rows + i * ROW_BYTES, bytes);
            prn->bill->rows += n;
        }
        NotifyUi();
    }
out:
    LeaveCriticalSection(&g_billLock);
}
