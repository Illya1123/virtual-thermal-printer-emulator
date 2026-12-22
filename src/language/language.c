// UI text: T(ClearAll) is the line "ClearAll" of the current language.
// New text: add a line to en.h and to the other languages.
// New language: copy en.h, translate it, add it to g_languages.
#include "platform/platform.h"

#define TEXT_LINE(id, text) TEXT_##id,
enum {
#include "language/en.h"
    TEXT_COUNT
};
#undef TEXT_LINE

#define TEXT_LINE(id, text) [TEXT_##id] = text,
static const struct {
    const WCHAR *code, *name;
    const WCHAR *text[TEXT_COUNT];
} g_languages[] = {
    {L"en", L"English", {
#include "language/en.h"
    }},
    {L"vi", L"Tiếng Việt", {
#include "language/vi.h"
    }},
};
#undef TEXT_LINE

#define LANGUAGE_COUNT ((int)ARRAYSIZE(g_languages))
#define T(id) Text(TEXT_##id)

static int g_language; // index in g_languages

static const WCHAR *Text(int id) {
    const WCHAR *text = g_languages[g_language].text[id];
    return text ? text : g_languages[0].text[id];
}

// Returns TRUE if it is not the language shown so far.
static BOOL LoadLanguage(void) {
    WCHAR code[8];
    int old = g_language, found = 0;
    ReadSetting(L"app", L"language", L"en", code, 8);
    for (int i = 0; i < LANGUAGE_COUNT; i++) if (!wcscmp(code, g_languages[i].code)) found = i;
    g_language = found;
    return g_language != old;
}
