#pragma once

// The host the modes talk to (HOME's selection, or a guest link's) and what
// it lets this phone use; HOME's list of the paired hosts; this phone as it
// introduces itself; what the app does when the connection changes (hosts_follow).
// (app_hosts.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "home_screen.h"
#include "hosts.h"
#include "screens.h"

struct App;

// The selected host
bool guest_mode(const App* app);
const char* selected_host(const App* app);
bool selected_allows(const App* app, NetCaps cap);
bool selected_full_access(const App* app);
bool watch_only(const App* app);
bool screen_offered(const App* app, Screen mode);

// HOME's list
int32_t home_hosts(const App* app, HomeHost* out);

// FORGET
void forget_host(App* app, int32_t index);

// This phone
void device_info(const App* app, NetDeviceInfo* info);
void networking_start(App* app);

// Following the connection
void hosts_follow(App* app);
