#include "web_shell.h"

static WebShell* g_shell = nullptr;   // the exported functions' (one app per page)

void web_shell_attach(WebShell* shell)
{
    g_shell = shell;
    if (shell != nullptr)
    {
        web_document_init(&shell->state, shell->state_writing, shell->state_published, WEB_SHELL_STATE_SIZE);
    }
}

WebShell* web_shell_attached()
{
    return g_shell;
}
