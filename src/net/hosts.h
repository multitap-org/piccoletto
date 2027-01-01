#pragma once

// The hosts (piccolos) this phone knows and the network to them, on
// frontends-common's frontend_net: this device's identity, the hosts it
// paired with, LAN discovery, pairing and connecting.
//
// Pairing (Andrés, 2026-11-25: the device asked has the code, because it
// grants the permissions; pairing v3 page). PAIR A DEVICE: on the LAN the
// phone asks a device it found, the device pops its code up with its
// PERMISSIONS ticked, and the phone's user types it; ENTER A CODE types a
// code a device elsewhere shows (its GENERATE PAIRING CODE) and meets it in
// the code's pairing room on the beacon. Its steps are multitap-net's
// NetPairTry (net_pair_flow.h, the same as piccolo's), in `pair`; pairing.h
// starts and follows them. GENERATE PAIRING CODE: the phone shows a code on the
// beacon (hosts_show_code, a short-lived listener: frontends-common's
// net_service) for a piccolo to type in its ENTER A CODE; that piccolo ticks
// last. piccoletto offers nothing, so it never grants: it only shows what it
// was given. Its steps are multitap-net's NetPairOffer, in `code`.
// The connection runs on its own thread (net_client_service.h: polled every
// millisecond; remote play's stream decoded there, its audio played there);
// the app's loop drains what it reported (hosts_update), never blocks. Every
// hosts_* function takes the thread's lock while it uses the connection.
// The lock guards only `net` (the client and its stream): every other member
// of Hosts is read and written on the app's thread alone.
//
// One header for the app (this one), one file per topic in src/net/: Hosts'
// members below are grouped by the file that works on them.
//
// Files, in piccoletto's settings folder (inside the app's own folder on
// Android, not shared storage):
//   net_identity.cfg  this phone's key (0600). Copying it makes another
//                     device this phone; losing it means pairing again.
//   net_devices.cfg   the devices paired with (net_trust: one record each, with
//                     what each lets us use; net_hosts.cfg from before
//                     2026-11-25 merges into it once)
//   hosts.cfg         what we last saw of each (address, beacon, speed), by key
//
// While connected: the ping (ENet's round trip, jitter, loss), read every
// 5 seconds; a speed test when a connection is made (rising rates, down then
// up, until the loss passes 2%; any paired level; once per run of the app
// for each host), kept per host (HOME shows it; the stream's quality later).
//
// FORGET unpairs on both sides when the host can be reached (it's told and
// forgets this phone too); offline, only here. A host that unpairs us is
// dropped from the list.
//
// Across the internet (Andrés: the same flow whatever the transport): a host
// that isn't on the LAN is met through its beacon: the one it was paired
// through, or the default one for a host paired on the LAN (Andrés, 2026-11-21: a phone that
// leaves home doesn't pair again). Such a host is tried at its LAN address
// first unless it was last met across the internet; no answer there, then
// the beacon:
// net_client_connect_beacon, UDP hole punching first, then WebRTC through
// the beacon's signaling. In a browser that's the only way (no LAN there:
// no discovery, no ENet; WebRTC only).
//
// Guest links (design-notes "Guest links", Andrés 2026-11-22): a link a
// piccolo made for its running game (https://<beacon>/join/<room>#<token>,
// net_guest.h) lets this phone watch, and play when the host gave a seat and
// a port is free, with no pairing. It's the host at HOSTS_GUEST
// (hosts_set_guest): not in `known`, never saved, met only through the
// beacon; the throwaway key is net_client's. A public room (public_rooms.h) is
// joined the same way, by the token its beacon lists, and its host's user
// accepts or refuses each device that asks.
//
// Discovery asks the LAN; only devices offering something the phone uses are
// listed for pairing (an old one, whose reply says nothing about that, too),
// never another piccoletto. A discovered host is matched to a paired one by
// its key id (discovery v3), which gives its LAN address now.
//
// The paired link (Andrés, 2026-12-17: two paired devices that are both
// online always keep a basic connection, even with no feature in use;
// paired_link.cpp on multitap-net's NetPairedLinks): a quiet connection to
// every paired host on the LAN, so FORGET there, a change of what it lets
// this phone use and presence reach the phone at once. It's light (Andrés,
// 2026-12-17): it takes none of the host's 8 places and the host shows it
// nowhere, so it stays up during GAMEPAD and REMOTE PLAY too. A host is ONLINE
// while its link (or the connection the modes use, on the LAN) is up;
// RECONNECTING once it has gone a second without answering, for 30 s while
// it's tried again (Andrés, 2026-12-17); then OFFLINE. REMOTE (across the
// internet) only while its beacon says it's registered there, or the modes'
// connection to it went through the beacon. In a browser the links go
// through the beacon: REMOTE while one is up (or its first try runs).
//
// The modes' connection holds through a silence (multitap-net's
// NET_SESSION_*): nothing heard for a second, the modes show CONNECTING held
// with a countdown and it keeps trying; the host back, it goes on; 60 s
// without a word, it closes (held_connecting.h).
//
// This phone is always discoverable while the app is open (Andrés,
// 2026-12-17): the listener of GENERATE PAIRING CODE (hosts->code) runs the
// whole time and answers LAN discovery; a piccolo that picks this phone in
// its PAIR A DEVICE asks to pair (pair_ask), and this phone pops its code up
// on PAIR (the GENERATE PAIRING CODE screen) for that piccolo's user to type
// and tick.

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_thread.h>

#include "device_name.h"
#include "net_beacon.h"
#include "net_client_service.h"
#include "net_content.h"
#include "net_discovery_list.h"
#include "net_guest.h"
#include "net_host.h"
#include "net_input.h"
#include "net_pair_flow.h"
#include "net_paired_links.h"
#include "net_service.h"
#include "net_settings.h"   // NetDevice
#include "net_speed.h"
#include "pad_link.h"
#include "piccoletto_strings.h"   // generated: Str, the words the screens show
#include "public_rooms.h"
#include "settings_file.h"

constexpr int32_t HOSTS_GUEST = -2;   // the guest link's host, as an index (hosts_set_guest)
// The network layer names the words a screen shows by Str and never holds a
// language: the app translates them (piccoletto_text). This one is "no words".
constexpr Str HOSTS_NO_TEXT = Str::count;

struct KnownHost
{
    uint8_t        key[NET_KEY_SIZE] = {};
    std::string    name;
    NetAddress     address;                 // last seen on the LAN; port 0 = never
    std::string    beacon;                  // its beacon ("" = the default one), for internet connections
    bool           internet = false;        // paired or last connected across the internet
    NetAppKind     kind = NetAppKind::piccolo;
    NetCaps        granted = 0;             // what it lets this phone use (its last word)
    bool           online = false;          // ONLINE: its paired link (or the modes' connection) is up on the LAN
    bool           remote = false;          // REMOTE: not online, and its beacon says it's there (or the modes'
                                            // connection to it went through the beacon)
    bool           reconnecting = false;    // RECONNECTING: not online, its link (or the modes' connection)
                                            // went silent less than 30 s ago and is tried again
    bool           unreachable = false;     // (a browser) this run: the last try to reach it (its beacon) found
                                            // nobody; until a connection gets through HOME says OFFLINE
    uint32_t       down_kbps = 0;           // last completed speed test: what got through, host -> phone
                                            // (0 = no data: never measured, or this run's test didn't complete)
    uint32_t       up_kbps = 0;             // phone -> host
    bool           measured = false;        // speed-tested since the app started
};


// The speed test running on the connection (see the top).
struct HostsSpeedTest
{
    bool              running = false;
    bool              waiting = false;      // a request is out, its report not in yet
    NetSpeedDirection direction = NetSpeedDirection::down;
    uint32_t          step = 0;             // into the rates
    uint32_t          next_id = 1;
    double            asked_at = 0.0;       // a report that never comes ends the test
    NetSpeedSender    sender;               // up (down is counted on the connection's thread: net.speed)
    // The host measured, by its key (the list may move meanwhile), and the
    // best of each direction so far: its KnownHost gets them only when the
    // test completes. One that doesn't is no data (0, as never measured: HOME
    // shows no speed) and is not saved over the last good one in hosts.cfg.
    uint8_t           key[NET_KEY_SIZE] = {};
    uint32_t          down_kbps = 0;
    uint32_t          up_kbps = 0;
};

enum class LinkStatus
{
    idle,
    connecting,
    ready,     // connected to `linked`
    failed,    // `refusal` says why
};

// The paired hosts and hosts.cfg (known_hosts.cpp).
struct HostsKnown
{
    std::vector<KnownHost> list;                // the same order as client.paired.trust.devices
    uint32_t               generation = 0;      // the device file's generation `list` was built from
    std::string            info_path;           // hosts.cfg
    SettingsFile           info;
    bool                   info_unreadable = false;   // hosts.cfg is there but could not be read: never saved over
};

// Found on the LAN (discovery.cpp).
struct HostsFound
{
    NetHost                discovery;           // our own client host for discovery replies
    NetDiscoveryList       list;                // multitap-net's: what answered, by address, paired by key
};

// The connection to one host (host_link.cpp).
struct HostsLink
{
    LinkStatus             status = LinkStatus::idle;
    int32_t                linked = -1;         // the known host connecting / connected
    NetAddress             connecting_to;       // the address of the connection running (kept when it's ready)
    bool                   connect_pending = false;     // `linked` is connected to once the last connection has closed
    bool                   lan_failed = false;  // this connection's LAN try got no answer: the beacon next
    NetClientRefusal       refusal = NetClientRefusal::none;   // why it failed
    bool                   has_stats = false;   // `stats` is the ready connection's
    uint32_t               silent_ms = 0;       // the ready connection heard nothing from the host this long
    NetLinkStats           stats;
    double                 next_stats = 0.0;    // when to read them again (every 5 s)
};

// PAIR A DEVICE: pairing with a device that shows a code (pairing.cpp).
// hosts_update gives the try its connection's events while it waits, and
// times it out; what it found since the app last looked waits here until
// pairing_follow takes it.
struct HostsPair
{
    NetPairTry             try_;                // multitap-net's steps: list, typing, checking, done
    bool                   code_wrong = false;  // a wrong code: the device shows a new one (the typed one goes)
    bool                   ended = false;       // back to the list with try_.notice (the pick and the typed code go)
};

// GENERATE PAIRING CODE and a piccolo's request: multitap-net's NetPairOffer
// (the shown code or the request's, PAIRED WITH, why a code went) on this
// phone's listener, which runs the whole time and answers LAN discovery
// (pairing.cpp). shown_grants stays 0: piccoletto grants nothing.
struct HostsCode
{
    NetPairOffer           offer;
    bool                   failed = false;      // the last code couldn't be shown (no identity, no listener): NETWORK ERROR
    bool                   running = false;     // `service` runs
    bool                   beacon_on = false;   // the listener waits on the beacon (a shown code, until its pairing is over)
    NetService             service;
};

// The paired links (paired_link.cpp): multitap-net's NetPairedLinks.
struct HostsPaired
{
    NetPairedLinks         links;
    bool                   running = false;     // started
    std::vector<NetPairedLinkWant>  wants;      // (reused each frame)
    std::vector<NetPairedLinkEvent> events;
};

// REMOTE PLAY and the host's game (remote_stream.cpp).
struct HostsStream
{
    uint8_t                flags = 0;           // remote play wanted (NET_STREAM_WANT_*): asked for once ready
    NetStreamTuning        tuning;              // how the host should run while we stream (the pacing)
    bool                   tuning_wanted = false;
    char                   user_name[NET_USER_NAME_SIZE] = {};   // NICKNAME, for the host's list of who plays
    NetStreamTuning        tuning_result;       // what the host applies (stream_tuning_result)
    bool                   has_tuning_result = false;
    bool                   game_known = false;  // the host has said whether a game runs (game_state)
    NetGameState           game;
    // HEADLESS MODE (Andrés): this phone took the game, piccolo's window is
    // hidden (headless_state). Ends with the stream or the connection.
    bool                   headless_on = false;      // the host runs headless
    bool                   headless_yours = false;   // ... for this phone
    // PAUSE (REMOTE PLAY granted, a game running): the host's "pause" action, from
    // its action list (sent when connected and whenever it changes).
    bool                   pause_offered = false;
    uint32_t               pause_causes = 0;         // NET_PAUSE_* (net_settings.h): USER is the toggle
    // The console we stream (stream_console: a link cable console, GBA 2),
    // once the host named it; `console_changes` counts its changes of
    // number (the app plays CONNECTING on each).
    bool                   console_known = false;
    NetStreamConsole       console;
    uint32_t               console_changes = 0;
    // The console the host lets us start on our port (console_offer: ▶ GBA
    // N; number 0 = none), sent when it changes.
    NetStreamConsole       console_offer = {0, "", ""};
    // The host's last stream_stats (every second while we stream; never from
    // an older host), and when it came (seconds).
    NetStreamHostStats     host_stats;
    double                 host_stats_at = -1.0;
};

// This phone's pad and DEVICES (host_ports.cpp).
struct HostsPorts
{
    NetRetroPadSender      pad_sender;          // this phone's pad 0, to the connected host
    NetRetroPadSender      pointer_sender;      // its pointer on the picture
    uint32_t               pointer_rest = 0;    // frames it still goes, off the picture
    int8_t                 pad_port = -1;       // the port pad 0 plays on there (controllers), -1 = none
    bool                   controllers_known = false;   // the host has said where our pads play (pad_port is real)
    // START's join tap (hosts_pad_join_due) waits for a port report the host
    // sent once it had our pad: one from before may say "no port" while the
    // host puts the pad back on its port as it arrives (a device back).
    bool                   pad_sent = false;            // this connection's first pad packet went
    uint32_t               pad_request = 0;             // the controllers request sent with it (0 = none: a guest)
    bool                   report_fresh = false;        // its answer came (a guest: its port, after the pad)
    double                 report_fresh_at = -1.0;      // when, on hosts_update's clock (-1 = not yet)
    // DEVICES (SETTINGS granted): who plays on the host's ports. Asked for once
    // (hosts_request_devices); the host sends the list again whenever it changes.
    bool                   devices_wanted = false;
    bool                   devices_known = false;
    std::vector<NetDevice> devices;
};

// A guest link (guest_link.cpp).
struct HostsGuest
{
    bool                   set = false;         // a guest link is set (hosts_set_guest)
    KnownHost              host;                // its host, as the screens see it (GAMEPAD, REMOTE PLAY)
    NetGuestLink           link;
    std::string            beacon;              // the link's beacon ("" = the default)
    NetGuestLevel          level = NetGuestLevel::watch;   // what the host gives us now
    uint8_t                port = NET_GUEST_NO_PORT;       // the port our pad plays on there
    // A guest whose host ended the session after it had joined (a game or
    // core change, the game stopping, STOP REMOTE PLAY): not a failure to
    // join, so the guest card says the host ended the stream.
    bool                   ended = false;
    // A public room's link: joined only if the device that answers is the one
    // the beacon lists (`host_check`). A link that was opened doesn't say
    // whether it is one: the connection waits (link.connect_pending) while
    // `lookup` asks the beacon's list.
    bool                   is_public = false;
    uint8_t                host_check[NET_GUEST_HOST_CHECK_SIZE] = {};
    PublicRoomLookup       lookup;
    // The host's user is being asked to accept this device since then
    // (hosts_update's clock; -1 = not now).
    double                 asking_since = -1.0;
};

struct Hosts
{
    // The whole (hosts.cpp): networking, this phone, the connection's service.
    bool                   ok = false;          // networking runs (false: no identity, no socket)
    bool                   lan = false;         // LAN discovery and ENet work here (not in a browser)
    NetClientService       net;                 // the connection, on its thread (net.client under its lock)
    NetDeviceInfo          device_info;         // this phone (hosts_create)
    std::string            settings_folder;     // hosts_create's
    std::string            identity_path;       // net_identity.cfg (the listener loads the key itself)
    // net_identity.cfg is there but could not be read (multitap-net's
    // net_identity_open_file): networking stays off and it is never saved over.
    bool                   identity_unreadable = false;
    std::string            trust_path;          // net_devices.cfg
    // Where the listener answers LAN discovery, set before hosts_create: the
    // app's NET_DISCOVERY_PORT (shared with every app on this device); 0 =
    // none (tests, which mustn't answer the real LAN, or a free one of theirs).
    uint16_t               discovery_port = 0;
    uint32_t               next_request = 1;    // ids for requests to the host
    bool                   trust_unreadable = false;   // net_devices.cfg is there but could not be read: a pairing
                                                       // isn't saved (the client's paired.readable, read each frame)

    // One part per file of src/net.
    HostsKnown             known;               // known_hosts.cpp
    HostsFound             found;               // discovery.cpp
    HostsLink              link;                // host_link.cpp
    HostsSpeedTest         speed;               // speed_test.cpp
    bool                   measure_wanted = false;  // run the speed test when this connection is ready (HOME's refresh)
    bool                   measure_only = false;    // connected only for that: leave once it's done
    HostsPair              pair;                // pairing.cpp
    HostsCode              code;                // pairing.cpp
    HostsStream            stream;              // remote_stream.cpp
    HostsPorts             ports;               // host_ports.cpp
    HostsGuest             guest;               // guest_link.cpp
    HostsPaired            paired;              // paired_link.cpp
};

// `settings_folder`: where the files above go; `info`: this phone (its name,
// kind, what it uses, its build proof). False (and networking off, the app
// runs on) when there's no identity or no socket.
bool hosts_create(Hosts* hosts, const char* settings_folder, const NetDeviceInfo* info);
void hosts_destroy(Hosts* hosts);

// Once per frame: discovery every few seconds, the client's events.
void hosts_update(Hosts* hosts, double now);

// This phone's name, sent to the hosts at every connection.
void hosts_set_name(Hosts* hosts, const char* phone_name);
// NICKNAME, sent with the stream's start, and now when one runs.
void hosts_set_user_name(Hosts* hosts, const char* user_name);

// Devices found on the network that offer something this phone uses, in
// order: the i-th one. PAIR A DEVICE's list: the paired ones too (marked
// PAIRED there, as piccolo's, and not picked for pairing).
int32_t hosts_listed_count(const Hosts* hosts);
const NetFoundDevice* hosts_listed(const Hosts* hosts, int32_t index);
// ... of them, the ones not paired yet (HOME's "+" counts these).
int32_t hosts_unpaired_count(const Hosts* hosts);
const NetFoundDevice* hosts_unpaired(const Hosts* hosts, int32_t index);

// GENERATE PAIRING CODE: shows a new code on `beacon` ("" = the default) for
// 5 minutes (hosts->code.offer; `now`: hosts_update's clock). False if it
// can't (networking is off, no identity, no listener: hosts->code.failed, NO
// NETWORK). pairing_end_shown takes it down and forgets it (CANCEL, leaving
// PAIR, DONE); a request that waited its turn comes up then.
bool hosts_show_code(Hosts* hosts, const char* beacon, double now);
void pairing_end_shown(Hosts* hosts);
// A link that names a host and its beacon (net_pair_link.h; the Android
// intent, the browser's '#'): it no longer pairs by itself (since 2026-11-22
// the phone shows its code); it opens PAIR. Its beacon ("" = the default),
// the one ENTER A CODE and GENERATE PAIRING CODE go through. False if `text`
// isn't one.
bool hosts_link_beacon(const char* text, std::string* beacon);
// A guest link (any form, net_guest_link_parse): the host at HOSTS_GUEST, to
// connect to with hosts_connect. False if `text` isn't one. hosts_clear_guest
// forgets it (leaving REMOTE PLAY).
bool hosts_set_guest(Hosts* hosts, const char* text);
void hosts_clear_guest(Hosts* hosts);
// The same with a room of the public list of `beacon` ("" = the default).
bool hosts_set_guest_room(Hosts* hosts, const char* beacon, const BeaconRoomRecord* room);
// Joining a public room, the host's user hasn't answered yet: true, with the
// seconds left before the host says no by itself (`now`: hosts_update's clock).
bool hosts_guest_asking(const Hosts* hosts, double now, uint32_t* seconds_left);
// `text` is the guest link that is set now (in any of its forms): opening it
// again changes nothing, opening another one leaves this one.
bool hosts_guest_is(const Hosts* hosts, const char* text);
// The paired hosts as the screens list them, by name whatever its case
// (Andrés, 2026-12-25): their places in hosts->known.list, at most `most`.
// Returns how many. (The list itself keeps the device file's order.)
int32_t hosts_by_name(const Hosts* hosts, int32_t* order, int32_t most);
// The one HOME shows when none was picked: the last one connected (kept in
// hosts.cfg), else the first by name. 0 with none paired.
int32_t hosts_first_shown(const Hosts* hosts);
// The host at `index` (HOSTS_GUEST included), or nullptr.
const KnownHost* hosts_host(const Hosts* hosts, int32_t index);
// Connect to a paired host (entering GAMEPAD...) / leave it. The speed test
// runs once it's ready (once per run for each host).
bool hosts_connect(Hosts* hosts, int32_t index);
void hosts_disconnect(Hosts* hosts);
// Stop pairing or connecting: PAIR A DEVICE back to its list (its notice
// stays), the link status back to idle.
void hosts_cancel(Hosts* hosts);

// While connected: this phone's pad (pad 0) as a RetroPad, once a frame
// (each packet repeats the last few states: a lost one costs nothing).
struct RetroPad;
// Returns the state's number (net_input.h's counter; 0: it didn't go).
uint32_t hosts_send_pad(Hosts* hosts, const RetroPad* pad);
// The finger or mouse on the picture (game_pointer.h), once a frame: it goes
// while it is on it, and a little after, so that its going away arrives too.
void     hosts_send_pointer(Hosts* hosts, const NetPointerState* state);

// The port this phone's pad plays on at the connected host (1..4), 0 when
// it isn't on one (START joins it) or there's no connection.
int32_t hosts_pad_port(const Hosts* hosts);

// Whether this phone's pad should tap START to join a port now (`now`:
// hosts_update's clock): the host said it isn't on one in a report sent once
// it had our pad, and nothing has said otherwise for HOSTS_JOIN_SETTLE_SECONDS
// after (the host tells when the pad goes back on its port by itself).
constexpr double HOSTS_JOIN_SETTLE_SECONDS = 0.3;
bool hosts_pad_join_due(const Hosts* hosts, double now);

// HOME's refresh: a speed test now. Connected to
// that host already: right away; else it connects, measures and leaves.
// False when it can't (no such host, offline, busy).
bool hosts_measure(Hosts* hosts, int32_t index);
// A host that isn't ONLINE now may still be met across the internet: REMOTE
// (Andrés, 2026-12-17, replacing 2026-11-30's "INTERNET until a try fails")
// only while its beacon says it's registered there or the modes' connection
// went through it (KnownHost::remote); else OFFLINE. In a browser (no LAN, no
// presence) every paired host is met through its beacon, so it is REMOTE
// until a try to reach it finds nobody (KnownHost::unreachable).
bool hosts_over_internet(const Hosts* hosts, const KnownHost* host);
// A speed test for that host is running (or connecting to run one).
bool hosts_measuring(const Hosts* hosts, int32_t index);

// FORGET: unpairs from a host. Online (and nothing else connected): it
// connects, tells the host (which forgets this phone too) and forgets it
// here; else only here. The list changes when it's done.
void hosts_forget(Hosts* hosts, int32_t index);

// Remote play: ask the connected host for its stream (video and audio) from
// now on, also after reconnecting; or stop it. The picture comes from
// hosts_take_frame, the audio plays by itself.
void hosts_stream_start(Hosts* hosts);
void hosts_stream_stop(Hosts* hosts);
// The newest picture, if one came since the last call (net_client_service_take_frame).
bool hosts_take_frame(Hosts* hosts, std::vector<uint8_t>* pixels, uint32_t* width, uint32_t* height,
                      FramePixelFormat* format, uint32_t* frame, NetStreamInfo* info, uint32_t* input = nullptr);
// What the host should do while this phone streams (stream_tuning: frame
// delay, run-ahead), sent with the stream and again when it changes. Only in
// the host's memory: its settings aren't touched.
void hosts_set_stream_tuning(Hosts* hosts, const NetStreamTuning* tuning);
// What the host applies now (false until it said).
bool hosts_stream_tuning_result(const Hosts* hosts, NetStreamTuning* tuning);
// How many pictures REMOTE PLAY takes in order (1 = only the newest; net_client_service_set_frame_queue).
void hosts_set_frame_queue(Hosts* hosts, uint32_t depth);
// The stream's counts (frames, losses, bytes, audio).
void hosts_stream_stats(Hosts* hosts, NetClientStreamStats* stats);
// Whether a game runs on the connected host: 1 yes, 0 no, -1 not known yet.
int32_t hosts_game_running(const Hosts* hosts);

// PAUSE: false when the connected host doesn't offer it to this phone (no
// game, no REMOTE PLAY there, not connected). Else why its game is paused
// (NET_PAUSE_* bits, 0 = it runs): USER is the one hosts_toggle_pause sets
// and lifts; the others (a window open there, its focus...) only it lifts.
bool hosts_pause(const Hosts* hosts, uint32_t* causes);
void hosts_toggle_pause(Hosts* hosts);

// DEVICES: ask the connected host who plays on its ports (SETTINGS granted; also
// after reconnecting). The list is in hosts->ports.devices once devices_known.
void hosts_request_devices(Hosts* hosts);
// Puts a device of the list on `port` (0..3) only; -1 = on none (it joins
// again with START). The host sends the new list.
void hosts_move_device(Hosts* hosts, const NetDevice* device, int8_t port);

// HEADLESS MODE: take the game (the host's window hides; needs STREAM and the
// stream running) or give it back. The host answers with its state
// (headless_on / headless_yours), also when it refused.
void hosts_go_headless(Hosts* hosts, bool on);
// HEADLESS MODE is offered: the owner's (a paired host), never a guest's.
bool hosts_headless_offered(const Hosts* hosts);
// ▶ GBA N: the console offered (its short name, "" = none; never on a guest
// link), and starting it.
const char* hosts_console_offered(const Hosts* hosts);
void hosts_start_console(Hosts* hosts);
// Whether REMOTE PLAY's stream is running now (asked for and connected).
bool hosts_streaming(const Hosts* hosts);

// The pads' status: offline, connecting, or ready with the last ping and loss.
PadLink hosts_pad_link(const Hosts* hosts);

// The words strings.txt has for a key multitap-net gives (net_client_refusal_key,
// net_pair_try_notice_key...), HOSTS_NO_TEXT for "" or a key it lacks
// (strings_test checks every one the library gives is there).
Str hosts_key_text(const char* key);
// Why a connection or a pairing was refused, for the screens to translate
// (HOSTS_NO_TEXT for none).
Str hosts_refusal_text(NetClientRefusal refusal);

// What the guest card and the web shell say when the link failed: the host
// ending the stream, or why it refused.
Str hosts_failure_text(const Hosts* hosts);
// Why PAIR A DEVICE's last try ended (its notice: PAIRING TIMED OUT, PAIRING
// FAILED, a refusal's words, or REMOVE THIS PHONE ON IT FIRST for a host that
// still lists this phone); HOSTS_NO_TEXT for none.
Str hosts_pair_notice_text(const Hosts* hosts);

