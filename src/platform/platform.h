// What the shared code needs from the operating system.
#pragma once
#include <stdio.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#define WOULD_BLOCK(e) ((e) == WSAEWOULDBLOCK)
#define strcasecmp _stricmp
#define MSG_NOSIGNAL 0
#define SocketError() WSAGetLastError()
#define PORT_OPTION SO_EXCLUSIVEADDRUSE
#define PORT_IN_USE(e) ((e) == WSAEADDRINUSE || (e) == WSAEACCES)
#else
#include <gtk/gtk.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sys/socket.h>
#include <strings.h>
#include <unistd.h>
#include <wchar.h>
typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef int BOOL;
typedef wchar_t WCHAR;
typedef unsigned COLORREF;
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define closesocket close
#define SD_SEND SHUT_WR
#define SD_BOTH SHUT_RDWR
#define SocketError() errno
#define WOULD_BLOCK(e) ((e) == EAGAIN)
#define PORT_OPTION SO_REUSEADDR // does not allow two listeners, only skips TIME_WAIT
#define PORT_IN_USE(e) ((e) == EADDRINUSE)
#define CP_UTF8 65001
#define ARRAYSIZE(a) (sizeof(a) / sizeof *(a))
#define RGB(r, g, b) ((COLORREF)((r) | (g) << 8 | (b) << 16))
typedef pthread_mutex_t CRITICAL_SECTION;
#define InitializeCriticalSection(m) pthread_mutex_init(m, NULL)
#define EnterCriticalSection pthread_mutex_lock
#define LeaveCriticalSection pthread_mutex_unlock
static inline int MulDiv(int a, int b, int c) { return (int)(((long long)a * b + c / 2) / c); }
#endif

// platform.c
static BOOL StartThread(void (*run)(void *), void *arg);
static unsigned TickCount(void);
static BOOL SameText(const WCHAR *a, const WCHAR *b); // ignores case

static BOOL SocketPair(SOCKET pair[2]); // connected to each other, the first one does not block
static BOOL IsDriverConnection(const struct sockaddr_in *peer, const struct sockaddr_in *local); // from the print spooler here
static BOOL HasUsbDriver(void);
static BOOL AttachUsb(int port, const char *busId); // may take seconds
static void OpenLink(const char *url);

static WCHAR DecodeChar(int codePage, const char *s, int n); // 0 if invalid
static WCHAR ComposeChar(WCHAR base, WCHAR mark);            // 0 if there is no such letter

typedef struct GlyphCell GlyphCell;
static GlyphCell *OpenGlyphCell(void);
static const BYTE *DrawGlyphCell(GlyphCell *cell, WCHAR c, int w, int h, BOOL bold); // 1 bpp, GLYPH_STRIDE per row
static void CloseGlyphCell(GlyphCell *cell);

static BOOL OpenSettings(const char *path); // NULL = the user's settings file
static void ReadSetting(const WCHAR *section, const WCHAR *key, const WCHAR *fallback, WCHAR *out, int chars);
static BOOL WriteSetting(const WCHAR *section, const WCHAR *key, const WCHAR *value); // key NULL deletes the section
static FILE *OpenDataFile(const char *name, int slot, const char *mode); // next to the settings
static FILE *CreatePicture(const WCHAR *folder, const WCHAR *file);     // in <saved bills>/<folder>
static void ShowPictures(const WCHAR *folder);
#define PATH_CHARS 260 // of the folder for saved bills, [app] folder. Empty: <Pictures>/Virtual Bill
static void LockSettings(void); // across processes
static void UnlockSettings(void);
