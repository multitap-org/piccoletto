// piccoletto's UI text against its translations and its font (as piccolo's
// tools/strings_check.cpp). Catches drift: a key added to strings.txt but not
// translated, a translation for a key that no longer exists or whose English
// changed since (its msgid), a translation whose printf conversions differ
// from English's, or a character the pixel font can't draw (a box). And
// every key multitap-net gives for words (a refusal, a pairing notice, the
// wrong code's line) has its entry: piccoletto finds them by key.
//
//   piccoletto_strings_test <lang directory> <code>...

#include <cstdio>
#include <cstring>
#include <string>

#include "host_fs.h"
#include "host_utf8.h"
#include "localization.h"
#include "net_client.h"
#include "net_pair_flow.h"
#include "piccoletto_strings.h"
#include "pixel_font.h"

static int g_failures = 0;

static void check_key(const Localization* strings, const char* key, const char* what)
{
    if (key[0] == '\0' || localization_find(strings, key) == UINT32_MAX)
    {
        std::printf("FAIL: %s: strings.txt has no \"%s\"\n", what, key);
        g_failures++;
    }
}

// The library's keys: every refusal (but none), every notice of both pairing
// sides (refused with and without unknown_host), the wrong code's line.
static void check_library_keys(const Localization* strings)
{
    static const NetClientRefusal REFUSALS[] = {
        NetClientRefusal::not_paired,     NetClientRefusal::pairing_closed,     NetClientRefusal::wrong_code,
        NetClientRefusal::refused,        NetClientRefusal::unknown_host,       NetClientRefusal::connection,
        NetClientRefusal::beacon_unreachable, NetClientRefusal::host_offline,   NetClientRefusal::no_route,
        NetClientRefusal::guest_full,     NetClientRefusal::guest_link,         NetClientRefusal::guest_kicked,
        NetClientRefusal::guest_netplay_app, NetClientRefusal::guest_refused,   NetClientRefusal::guest_other_host,
    };
    for (size_t i = 0; i < sizeof(REFUSALS) / sizeof(REFUSALS[0]); i++)
    {
        check_key(strings, net_client_refusal_key(REFUSALS[i]), "a refusal");
        check_key(strings, net_pair_notice_key(NetPairNotice::refused, REFUSALS[i]), "a pairing refused");
    }
    static const NetPairNotice NOTICES[] = {NetPairNotice::timed_out, NetPairNotice::failed, NetPairNotice::refused,
                                            NetPairNotice::too_many_wrong};
    for (size_t i = 0; i < sizeof(NOTICES) / sizeof(NOTICES[0]); i++)
    {
        check_key(strings, net_pair_notice_key(NOTICES[i], NetClientRefusal::none), "a pairing notice");
    }
    check_key(strings, net_pair_wrong_code_key(), "the wrong code's line");
}

// Every character of `text` has a glyph (line breaks aside).
static void check_glyphs(const char* text, const char* key, const char* language)
{
    const char* cursor = text;
    uint32_t codepoint = host_utf8_next(&cursor);
    while (codepoint != 0)
    {
        uint8_t rows[PIXEL_FONT_CELL_HEIGHT] = {};
        if (codepoint != '\n' && !pixel_font_glyph_rows(codepoint, rows))
        {
            std::printf("FAIL: %s %s: U+%04X has no glyph in the pixel font\n", language, key, codepoint);
            g_failures++;
        }
        codepoint = host_utf8_next(&cursor);
    }
}

// The text between the quotes of a .po line (`msgctxt "..."`), its escapes
// undone (\" \\ \n: all strings.txt has).
static std::string quoted(const std::string* line)
{
    std::string text;
    size_t start = line->find('"');
    size_t end = line->rfind('"');
    if (start == std::string::npos || end <= start)
    {
        return text;
    }
    for (size_t i = start + 1; i < end; i++)
    {
        char c = (*line)[i];
        if (c == '\\' && i + 1 < end)
        {
            i++;
            c = (*line)[i] == 'n' ? '\n' : (*line)[i];
        }
        text += c;
    }
    return text;
}

// Each entry of the file names a key strings.txt has, with its English as it
// is now: the loader skips an unknown key quietly (another version's file),
// and a stale msgid means the English changed and the translation may not
// say the same any more.
static void check_entries(const Localization* strings, const std::string* all_text, const char* code)
{
    std::string key;
    size_t at = 0;
    while (at < all_text->size())
    {
        size_t end = all_text->find('\n', at);
        end = end == std::string::npos ? all_text->size() : end;
        std::string line = all_text->substr(at, end - at);
        at = end + 1;
        if (line.rfind("msgctxt ", 0) == 0)
        {
            key = quoted(&line);
            if (localization_find(strings, key.c_str()) == UINT32_MAX)
            {
                std::printf("FAIL: %s: %s is not a key of strings.txt\n", code, key.c_str());
                g_failures++;
                key.clear();
            }
        }
        else if (line.rfind("msgid ", 0) == 0 && !key.empty())
        {
            uint32_t id = localization_find(strings, key.c_str());
            std::string english = quoted(&line);
            if (english != strings->table[id].english)
            {
                std::printf("FAIL: %s: %s's msgid is not its English now (\"%s\")\n", code, key.c_str(), strings->table[id].english);
                g_failures++;
            }
            key.clear();
        }
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <lang directory> <code>...\n", argv[0]);
        return 2;
    }
    if (!pixel_font_init())
    {
        std::printf("FAIL: the pixel font didn't start\n");
        return 1;
    }

    const LocalizedString* table = piccoletto_strings_table();
    uint32_t count = static_cast<uint32_t>(Str::count);
    Localization strings = {};
    if (!localization_init(&strings, table, count))
    {
        std::printf("FAIL: the strings table is broken (see the log)\n");
        return 1;
    }
    for (uint32_t i = 0; i < count; i++)
    {
        check_glyphs(table[i].english, table[i].key, "en");
    }
    check_library_keys(&strings);

    for (int i = 2; i < argc; i++)
    {
        const char* code = argv[i];
        std::string path = std::string(argv[1]) + "/" + code + ".po";
        uint8_t* data = nullptr;
        size_t size = 0;
        if (!host_fs_read_file(path.c_str(), &data, &size) || !localization_load_po(&strings, path.c_str(), code))
        {
            std::printf("FAIL: could not read %s\n", path.c_str());
            g_failures++;
            delete[] data;
            continue;
        }
        std::string text(size, '\0');
        for (size_t c = 0; c < size; c++)
        {
            text[c] = static_cast<char>(data[c]);
        }
        delete[] data;
        check_entries(&strings, &text, code);
        // The loader keeps English for a translation whose printf conversions
        // differ from English's (undefined behaviour in snprintf): fail here
        // so it is fixed, not silently shown in English. The log says which.
        if (strings.refused > 0)
        {
            std::printf("FAIL: %s: %u translation(s) refused, their printf conversions differ from English (see the log)\n", code,
                        strings.refused);
            g_failures++;
        }
        // Language names are shown in their own language: not translated.
        for (uint32_t id = 0; id < count; id++)
        {
            bool language_name = std::strncmp(table[id].key, "value_language_", 15) == 0 &&
                                 std::strcmp(table[id].key, "value_language_auto") != 0;
            if (strings.translations[id].empty() && !language_name)
            {
                std::printf("FAIL: %s: %s is not translated\n", code, table[id].key);
                g_failures++;
            }
            check_glyphs(localization_get(&strings, id), table[id].key, code);
        }
    }

    if (g_failures == 0)
    {
        std::printf("strings: all checks passed (%u strings)\n", count);
        return 0;
    }
    std::printf("strings: %d check(s) failed\n", g_failures);
    return 1;
}
