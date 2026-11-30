#pragma once

// The browser shell (web_shell.h): the page has the controls; what it asked
// for runs here, and the app's state goes back to it once a frame.
// (app_web.cpp; each function's comment is at its definition.)

#include "app_includes.h"

struct App;

// Commands from the page
void run_web_commands(App* app);

// State for the page
void publish_web_state(App* app);
