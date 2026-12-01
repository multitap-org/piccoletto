// The page's bridge (src/ui/web_shell.h) without a browser: the state as
// JSON (commas, nesting, escapes, a state too long), the commands' queue, and
// the numbers the page's script has for the commands and the screens against
// the program's enums.
//
//   piccoletto_web_shell_test <web_shell.h> <screens.h> <piccoletto-shell.js>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "web_shell.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        g_failures++;
    }
}

struct Named
{
    std::string name;
    long        value = 0;
};

static bool read_file(const char* path, std::string* out)
{
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr)
    {
        return false;
    }
    char buffer[4096];
    size_t got = 0;
    while ((got = std::fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        out->append(buffer, got);
    }
    std::fclose(file);
    return true;
}

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// The text between the '{' after `start` and its '}', comments out.
static std::string block_after(const std::string* text, const char* start)
{
    size_t at = text->find(start);
    if (at == std::string::npos)
    {
        return "";
    }
    size_t open = text->find('{', at);
    size_t close = text->find('}', open);
    if (open == std::string::npos || close == std::string::npos)
    {
        return "";
    }
    std::string block = text->substr(open + 1, close - open - 1);
    std::string out;
    size_t i = 0;
    while (i < block.size())
    {
        if (block.compare(i, 2, "//") == 0)
        {
            while (i < block.size() && block[i] != '\n')
            {
                i++;
            }
            continue;
        }
        out += block[i];
        i++;
    }
    return out;
}

// "name <separator> number" items split by commas ('=' in the enum, ':' in
// the script); an item with no number counts up from the last (an enum's).
static void read_named(const std::string* block, char separator, std::vector<Named>* out)
{
    long next = 0;
    size_t i = 0;
    while (i < block->size())
    {
        size_t end = block->find(',', i);
        if (end == std::string::npos)
        {
            end = block->size();
        }
        std::string item = block->substr(i, end - i);
        i = end + 1;
        size_t first = 0;
        while (first < item.size() && !name_char(item[first]))
        {
            first++;
        }
        size_t last = first;
        while (last < item.size() && name_char(item[last]))
        {
            last++;
        }
        if (last == first)
        {
            continue;
        }
        Named named;
        named.name = item.substr(first, last - first);
        size_t mark = item.find(separator, last);
        named.value = mark != std::string::npos ? std::strtol(item.c_str() + mark + 1, nullptr, 10) : next;
        next = named.value + 1;
        out->push_back(named);
    }
}

static bool same_named(const std::vector<Named>* a, const std::vector<Named>* b)
{
    if (a->size() != b->size())
    {
        return false;
    }
    for (size_t i = 0; i < a->size(); i++)
    {
        if ((*a)[i].name != (*b)[i].name || (*a)[i].value != (*b)[i].value)
        {
            std::fprintf(stderr, "  differs at %s / %s\n", (*a)[i].name.c_str(), (*b)[i].name.c_str());
            return false;
        }
    }
    return true;
}

int main(int argc, char** argv)
{
    if (argc < 4)
    {
        std::fprintf(stderr, "usage: piccoletto_web_shell_test <web_shell.h> <screens.h> <piccoletto-shell.js>\n");
        return 2;
    }
    static WebShell shell;   // (64 KB: not on the stack)

    // The state: keys and values, nested objects and arrays, commas only between items.
    web_shell_begin(&shell);
    web_shell_string(&shell, "name", "PHONE");
    web_shell_int(&shell, "port", -3);
    web_shell_bool(&shell, "on", true);
    web_shell_number(&shell, "rate", 1.5);
    web_shell_open(&shell, "hosts", '[');
    web_shell_open(&shell, nullptr, '{');
    web_shell_string(&shell, "name", "A");
    web_shell_close(&shell, '}');
    web_shell_open(&shell, nullptr, '{');
    web_shell_close(&shell, '}');
    web_shell_string(&shell, nullptr, "B");
    web_shell_close(&shell, ']');
    web_shell_bool(&shell, "last", false);
    web_shell_end(&shell);
    const char* expected = "{\"name\":\"PHONE\",\"port\":-3,\"on\":true,\"rate\":1.500,\"hosts\":[{\"name\":\"A\"},{},\"B\"],\"last\":false}";
    check(std::strcmp(shell.published, expected) == 0, "state: keys, values, nesting, commas");

    // Names are typed by people: quotes, backslashes and control characters
    // are escaped, UTF-8 goes through, no string is "".
    web_shell_begin(&shell);
    web_shell_string(&shell, "n", "A\"B\\C\nD\tE\xC3\xB1");
    web_shell_string(&shell, "none", nullptr);
    web_shell_end(&shell);
    check(std::strcmp(shell.published, "{\"n\":\"A\\\"B\\\\C\\u000aD\\u0009E\xC3\xB1\",\"none\":\"\"}") == 0, "state: escapes");

    // A state too long is not published: the page keeps the last whole one.
    std::string last = shell.published;
    std::string long_text(1000, 'X');
    web_shell_begin(&shell);
    for (int32_t i = 0; i < 40; i++)
    {
        web_shell_string(&shell, "k", long_text.c_str());
    }
    web_shell_end(&shell);
    check(shell.overflow && last == shell.published, "state: too long, the last whole one stays");
    web_shell_begin(&shell);
    web_shell_int(&shell, "a", 1);
    web_shell_end(&shell);
    check(!shell.overflow && std::strcmp(shell.published, "{\"a\":1}") == 0, "state: the next one that fits is published");

    // The commands come out oldest first.
    for (int32_t i = 0; i < 3; i++)
    {
        shell.queue[i].command = WebCommand::select;
        shell.queue[i].a = i;
    }
    shell.count = 3;
    WebShellCommand command;
    bool in_order = true;
    for (int32_t i = 0; i < 3; i++)
    {
        in_order = in_order && web_shell_next(&shell, &command) && command.a == i;
    }
    check(in_order && !web_shell_next(&shell, &command), "queue: oldest first, then empty");

    // The page's numbers are the program's: WebCommand against
    // PICCOLETTO_CMD, Screen against PICCOLETTO_SCREEN.
    std::string header;
    std::string screens;
    std::string script;
    check(read_file(argv[1], &header) && read_file(argv[2], &screens) && read_file(argv[3], &script), "the three files open");
    std::string enum_block = block_after(&header, "enum class WebCommand");
    std::string cmd_block = block_after(&script, "const PICCOLETTO_CMD");
    std::vector<Named> in_program;
    std::vector<Named> in_page;
    read_named(&enum_block, '=', &in_program);
    read_named(&cmd_block, ':', &in_page);
    check(in_program.size() >= 20 && same_named(&in_program, &in_page), "commands: the page's table is WebCommand");
    std::string screen_block = block_after(&screens, "enum class Screen");
    std::string page_screen_block = block_after(&script, "const PICCOLETTO_SCREEN");
    std::vector<Named> screens_in_program;
    std::vector<Named> screens_in_page;
    read_named(&screen_block, '=', &screens_in_program);
    read_named(&page_screen_block, ':', &screens_in_page);
    check(screens_in_program.size() == 5 && same_named(&screens_in_program, &screens_in_page), "screens: the page's table is Screen");

    std::printf("%s\n", g_failures == 0 ? "web_shell: all passed" : "web_shell: FAILED");
    return g_failures == 0 ? 0 : 1;
}
