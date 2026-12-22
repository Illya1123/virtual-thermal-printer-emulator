// Who may print: "192.168.1.20, 192.168.1.0/24, POS-01, driver". An empty list lets everyone in.
#include "printer/printer.h"

enum { RULE_BAD, RULE_NET, RULE_HOST, RULE_DRIVER };

static char g_blockedIp[46]; // last refused sender, g_billLock
static unsigned g_blockedAt;

// Takes the next entry off the list.
static BOOL NextRule(const WCHAR **list, char out[64]) {
    const WCHAR *s = *list + wcsspn(*list, L",; \t");
    int n = 0;
    for (; *s && !wcschr(L",; \t", *s); s++) if (n < 63) out[n++] = *s > 32 && *s < 127 ? (char)*s : '?';
    if (n == 63) out[0] = '?'; // too long
    out[n] = 0;
    *list = s;
    return n > 0;
}

static int ParseRule(const char *rule, unsigned *net, unsigned *mask) {
    char ip[64], *slash, *end;
    struct in_addr a;
    long bits = 32;
    BOOL letter = FALSE;
    if (!strcasecmp(rule, "driver")) return RULE_DRIVER;
    strcpy(ip, rule);
    if ((slash = strchr(ip, '/'))) {
        *slash = 0;
        bits = strtol(slash + 1, &end, 10);
        if (!isdigit((BYTE)slash[1]) || *end || bits > 32) return RULE_BAD;
    }
    if (inet_pton(AF_INET, ip, &a) == 1) {
        *mask = bits ? htonl(~0u << (32 - bits)) : 0;
        *net = a.s_addr & *mask;
        return RULE_NET;
    }
    for (const char *c = rule; *c; c++) {
        if (!isalnum((BYTE)*c) && !strchr("-._", *c)) return RULE_BAD;
        letter |= isalpha((BYTE)*c) != 0;
    }
    return letter ? RULE_HOST : RULE_BAD; // digits only is a mistyped address
}

// Returns FALSE and the entry that makes no sense.
static BOOL CheckRules(const WCHAR *list, char bad[64]) {
    unsigned net, mask;
    while (NextRule(&list, bad)) if (ParseRule(bad, &net, &mask) == RULE_BAD) return FALSE;
    return TRUE;
}

static BOOL HostHasAddress(const char *host, unsigned ip) {
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *all, *a;
    if (getaddrinfo(host, NULL, &hints, &all)) return FALSE;
    for (a = all; a; a = a->ai_next) if (((struct sockaddr_in *)a->ai_addr)->sin_addr.s_addr == ip) break;
    freeaddrinfo(all);
    return a != NULL;
}

static BOOL IsAllowed(const WCHAR *list, SOCKET s) {
    struct sockaddr_in peer = {0}, local = {0};
    socklen_t len = sizeof peer, localLen = sizeof local;
    char rule[64];
    unsigned net, mask;
    BOOL any = FALSE;
    getpeername(s, (struct sockaddr *)&peer, &len);
    getsockname(s, (struct sockaddr *)&local, &localLen);
    unsigned ip = peer.sin_addr.s_addr, self = htonl(INADDR_LOOPBACK);
    BOOL own = ip == local.sin_addr.s_addr; // this computer, through any of its addresses
    while (NextRule(&list, rule)) {
        any = TRUE;
        switch (ParseRule(rule, &net, &mask)) {
        case RULE_NET: if ((ip & mask) == net || (own && (self & mask) == net)) return TRUE; break;
        case RULE_HOST: if (HostHasAddress(rule, ip) || (own && HostHasAddress(rule, self))) return TRUE; break;
        case RULE_DRIVER: if (own && IsDriverConnection(&peer, &local)) return TRUE; break;
        }
    }
    return !any;
}
