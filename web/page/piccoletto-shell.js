// piccoletto's controls in the page (Andrés, 2026-11-22: "the app remains
// the same, the controls are outside"). The app runs as on a phone; this
// reads its state (piccoletto_web_state, src/ui/web_shell.h) about ten times a
// second and draws the sidebar (SETTINGS and PAIR), HOME's card, GAMEPAD, the quick menu and the guest's card from it. Everything the
// page does goes back as the app's own actions (piccoletto_web_command):
// the app keeps one path, and its state is the only truth.
// Mockups: piccolo-agents docs/mockups/piccoletto-web and web-sidebar.

'use strict';

// web_shell.h's WebCommand.
const PICCOLETTO_CMD = {
  go: 0, select: 1, menu: 2, pair_enter: 3, pair_cancel: 4, pair_done: 5, forget: 6, measure: 7,
  set_name: 8, set_shader: 9, set_pacing: 10, set_vibrate: 11, headless: 12, pause: 13, devices: 14,
  move_device: 15, shader_answer: 16, open_link: 17, pair_lan: 18, pair_mode: 19, set_theme: 20, first_start_done: 21,
  set_stats: 22, bad_link_ok: 23, set_scaling: 24, set_max_offscreen: 25, set_filter: 26, set_color_profile: 27,
  set_user_name: 28,
};
const PICCOLETTO_SCREEN = { home: 0, pair: 1, gamepad: 2, remote_play: 3, settings: 4, debug: 5, first_start: 6, rooms: 7 };
// The themes' names in the page's sentence case, by the app's keys (retroui's
// retro_ui_theme_key; the state's settings.themes says which are HD).
const PICCOLETTO_THEME_NAMES = {
  blue: 'Blue', purple: 'Indigo', zsnes: 'ZSNES', black: 'Black', gray8: '8-bit gray', red8: '8-bit red',
  gray16a: '16-bit gray A', gray16b: '16-bit gray B', xenon_white: 'Xenon white', acid_black: 'Acid black',
  dolphin_white: 'Dolphin white', dolphin_black: 'Dolphin black', gray32: '32-bit gray', monolith_black: 'Monolith black',
  black_hd: 'Black', spice: 'Spice',
};
const PICCOLETTO_POLL_MS = 100;
// REMOTE PLAY's HUD: how good the connection is, as 4..1 lit bars. The first
// row whose limits the connection meets gives the bars; none met gives 1.
// fps_share is the picture's frames here against the frames the host sent
// (only once the host sends its numbers). 4 bars are white in the square and
// green in the card, 3 amber, 2 and 1 red.
const PICCOLETTO_HUD_LEVELS = [
  { bars: 4, ping_ms: 50, loss: 0.01, fps_share: 0.95 },
  { bars: 3, ping_ms: 100, loss: 0.03, fps_share: 0.85 },
  { bars: 2, ping_ms: 150, loss: 0.08, fps_share: 0.6 },
];
const PICCOLETTO_HUD_PLACE_KEY = 'piccoletto-hud-place-';   // + portrait or landscape
const PICCOLETTO_PACING = ['Latency', 'Balanced', 'Smooth'];
// REMOTE PLAY's picture: piccolo's SCALING, FILTER and COLOR PROFILE in the
// page's case, in the order of frontends-common's picture_settings.h (the
// state's settings.scaling / filter / color_profile index them).
const PICCOLETTO_SCALING = ['Full', 'Integer (under)', 'Integer (over)', 'Integer (auto)'];
const PICCOLETTO_SCALING_AUTO = 3;
const PICCOLETTO_FILTER = ['Nearest', 'Bilinear', 'Sharp bilinear'];
const PICCOLETTO_COLOR_PROFILE = ['None', 'Game Boy Advance', 'GBA SP (AGS-101)', 'GBA (Switch Online)', 'Game Boy Color',
  'GBC (Gambatte)', 'Game Boy Micro', 'Nintendo DS', 'DS Lite', 'PSP', 'Switch OLED', 'Palm', 'VisualBoyAdvance', 'NTSC (TV)'];
// MAX OFFSCREEN: 0% to 50% in steps of 0.5 (the command takes half percents).
const PICCOLETTO_OFFSCREEN = Array.from({ length: 101 }, function (_, i) { return (i / 2) + '%'; });
const piccoletto_shell = {
  state: null,          // the app's, last read
  colors: '',           // the theme colors last put on the page (JSON)
  text: '',             // its JSON (redrawn only when it changes)
  active: false,        // the app has its web shell on (else ?ui=app: the page steps aside)
  screen: '',           // the app's, at the last render
  pane_page: 'settings',   // the sidebar's: menu (the quick menu), settings or pair
  menu: false,          // the app's quick menu was up at the last render
  tab: 'play',          // the quick menu's
  picked: -1,           // DEVICES: the device picked to move (index in the host's list)
  forget_asked: -1,     // a host whose FORGET was pressed once (pressed again: forgotten)
  vibrate_sent: null,   // the "Vibrate on press" value the HTML pad was last given
  join_link: '',        // a guest link the page was opened with, until JOIN
  join_now: false,      // ?try=1 (the home page's Try now): the link is joined at the first state, no JOIN card
  first_start_later: false,   // opened with a link: the first start card waits for the next plain start
  wait_step: 0,         // the waiting lights' turn
};

// A device's name as typed: at most `max` characters (the app's
// NET_DEVICE_NAME_TYPED_MAX, the state's settings.name_max), counted as
// characters, not UTF-16 units (maxlength counts those). Every name field.
function piccoletto_name_limit(field, max) {
  const characters = Array.from(field.value);
  if (max > 0 && characters.length > max) {
    field.value = characters.slice(0, max).join('');
  }
}

// A name field, as every card and panel has it. `without`: the name that stands for an empty one, faint.
function piccoletto_name_field(id, value, without) {
  const hint = without === undefined ? '' : ' placeholder="' + multitap_sidebar_escape(without) + '"';
  return '<input class="field" id="' + id + '" autocomplete="off" value="' + multitap_sidebar_escape(value) + '"' + hint + '>';
}

// THEME's choices, sorted by name, " (HD)" after an HD theme's (as piccolo's THEME).
// A <select> of `labels`, `picked` chosen (SETTINGS' picture, shader and pacing).
function piccoletto_list_select(id, labels, picked) {
  let html = '<select class="field" id="' + id + '">';
  labels.forEach(function (label, i) {
    html += '<option value="' + i + '"' + (i === picked ? ' selected' : '') + '>' + multitap_sidebar_escape(label) + '</option>';
  });
  return html + '</select>';
}

// A setting's row: its name and its field.
function piccoletto_setting(id, label, field) {
  return '<li class="setting"><label for="' + id + '">' + label + '</label>' + field + '</li>';
}

function piccoletto_theme_select(id, s) {
  const themes = s.settings.themes.map(function (theme, i) {
    return { index: i, name: (PICCOLETTO_THEME_NAMES[theme.key] || theme.key) + (theme.hd ? ' (HD)' : '') };
  });
  themes.sort(function (a, b) { return a.name < b.name ? -1 : (a.name > b.name ? 1 : 0); });
  let html = '<select class="field" id="' + id + '">';
  for (const theme of themes) {
    html += '<option value="' + theme.index + '"' + (theme.index === s.settings.theme ? ' selected' : '') + '>' +
            multitap_sidebar_escape(theme.name) + '</option>';
  }
  return html + '</select>';
}

// The name typed in `id` (the app keeps it when it's blank: nothing is sent then).
function piccoletto_send_name(id) {
  const field = document.getElementById(id);
  if (field !== null && field.value.trim() !== '') {
    piccoletto_cmd(PICCOLETTO_CMD.set_name, 0, 0, field.value);
  }
}

function piccoletto_ready() {
  return typeof Module !== 'undefined' && Module.ccall && typeof Module._piccoletto_web_state === 'function';
}

// The name the page last read for a host / a device: sent with the command
// that acts on it, so the app refuses an index the list has moved from under.
function piccoletto_host_name(index) {
  const hosts = piccoletto_shell.state !== null ? piccoletto_shell.state.hosts : [];
  return index >= 0 && index < hosts.length ? hosts[index].name : '';
}

function piccoletto_device_name(index) {
  const list = piccoletto_shell.state !== null ? piccoletto_shell.state.devices.list : [];
  return index >= 0 && index < list.length ? list[index].name : '';
}

function piccoletto_cmd(command, a, b, text) {
  if (!piccoletto_ready()) {
    return;
  }
  Module.ccall('piccoletto_web_command', 'number', ['number', 'number', 'number', 'string'],
               [command, a || 0, b || 0, text || '']);
  piccoletto_shell.text = '';   // redraw at the next poll even if nothing else changed
}

// --- reading the app -----------------------------------------------------------

function piccoletto_poll() {
  if (!piccoletto_ready()) {
    return;
  }
  if (!piccoletto_shell.active) {
    const active = Module.ccall('piccoletto_web_active', 'number', [], []);
    if (active < 0) {
      return;   // main() hasn't started: ask again
    }
    if (active === 0) {
      document.body.classList.add('app-ui');   // ?ui=app: the app's own screens
      return;
    }
    piccoletto_shell.active = true;
  }
  const text = Module.ccall('piccoletto_web_state', 'string', [], []);
  if (text === '') {
    return;   // no frame yet
  }
  piccoletto_shell.wait_step++;
  if (text === piccoletto_shell.text && !piccoletto_waiting()) {
    return;
  }
  piccoletto_shell.text = text;
  try {
    piccoletto_shell.state = JSON.parse(text);
  } catch (error) {
    return;   // not written yet
  }
  // ?try=1: JOIN as soon as the app answers, with the name it already has.
  // (Without a click in this frame the sound waits for its first touch,
  // unless the parent's iframe has allow="autoplay".)
  if (piccoletto_shell.join_now && piccoletto_shell.join_link !== '') {
    piccoletto_cmd(PICCOLETTO_CMD.open_link, 0, 0, piccoletto_shell.join_link);
    piccoletto_shell.join_link = '';
    return;   // (the next poll draws the joining screen)
  }
  // The pad's buzz follows the setting: given at the first state (the
  // saved value) and whenever it changes (multitap-pad.js starts with true).
  const vibrate = piccoletto_shell.state.settings.vibrate;
  if (vibrate !== piccoletto_shell.vibrate_sent && typeof multitap_pad_set_vibrate === 'function') {
    multitap_pad_set_vibrate(vibrate);
    piccoletto_shell.vibrate_sent = vibrate;
  }
  piccoletto_render();
}

function piccoletto_waiting() {
  const s = piccoletto_shell.state;
  if (s === null) {
    return false;
  }
  const p = s.pair;
  const pairing = s.screen === 'pair' &&
                  ((p.mode === 'device' && p.step === 'typing' && (!p.code_ready || p.checking)) ||
                   (p.mode === 'code' && (p.code_step === 'showing' || p.code_step === 'starting')));
  return pairing || (s.guest.on && s.link.state === 'connecting');
}

// The four port lights one at a time, 1 2 3 4 3 2 1 ... (retroui's port_indicators).
function piccoletto_wait_lights() {
  const order = [0, 1, 2, 3, 2, 1];
  const lit = order[Math.floor(piccoletto_shell.wait_step / 2) % order.length];
  let html = '<span class="leds">';
  for (let i = 0; i < 4; i++) {
    html += '<i class="' + (i === lit ? 'on' : '') + '">' + (i + 1) + '</i>';
  }
  return html + '</span>';
}

function piccoletto_port_lights(port) {
  let html = '<span class="leds">';
  for (let i = 0; i < 4; i++) {
    html += '<i class="' + (i === port ? 'on' : '') + '">' + (i + 1) + '</i>';
  }
  return html + '</span>';
}

function piccoletto_selected_host() {
  const s = piccoletto_shell.state;
  return s.selected >= 0 && s.selected < s.hosts.length ? s.hosts[s.selected] : null;
}

function piccoletto_host_where(host) {
  if (host.online) {
    return 'On the LAN';
  }
  if (host.reconnecting) {
    return 'Reconnecting…';
  }
  return host.internet ? 'Remote' : 'Offline';
}

// --- drawing the page ------------------------------------------------------------

// The picked theme's colors over site.css's (the state's settings.colors, by
// site.css's variable names), so the page wears the theme the app draws with.
function piccoletto_apply_colors(colors) {
  if (colors === undefined || piccoletto_shell.colors === JSON.stringify(colors)) {
    return;
  }
  piccoletto_shell.colors = JSON.stringify(colors);
  const root = document.documentElement.style;
  for (const name in colors) {
    root.setProperty('--' + name, colors[name]);
  }
  const meta = document.querySelector('meta[name="theme-color"]');
  if (meta !== null) {
    meta.setAttribute('content', colors.band);
  }
}

function piccoletto_render() {
  const s = piccoletto_shell.state;
  const modes = s.screen === 'gamepad' || s.screen === 'remote_play';
  document.body.classList.toggle('playing', modes);
  document.body.classList.toggle('streaming', s.screen === 'remote_play');
  document.body.classList.toggle('mode-gamepad', s.screen === 'gamepad');
  const plays = modes && !(s.guest.on && !s.guest.play) && !s.link.watch_only;
  multitap_pad_set_allowed(plays);
  document.getElementById('ms-game-pad').hidden = !plays;
  const aspect = s.screen === 'remote_play' && s.link.picture ? s.link.aspect : 0;
  multitap_page_game(modes, aspect);
  // PAIR lives in the sidebar: the app going to its PAIR opens it there. Only
  // then: after "\u2039" or "\u00d7" the last state read still says PAIR.
  if (s.screen === 'pair' && piccoletto_shell.screen !== 'pair') {
    multitap_sidebar_set_open(true);
    piccoletto_shell.pane_page = 'pair';
  }
  piccoletto_shell.screen = s.screen;
  piccoletto_follow_menu(s);
  piccoletto_apply_colors(s.settings.colors);
  piccoletto_render_cover(s);
  piccoletto_render_picture(s);
  piccoletto_render_hud(s);
  piccoletto_render_pane(s);
  piccoletto_render_sheet(s);
}

// What covers the canvas when nothing streams: HOME's card, GAMEPAD, a guest's card.
function piccoletto_render_cover(s) {
  const cover = document.getElementById('cover');
  // Typing in a card's field: don't redraw it under the fingers.
  if (document.activeElement !== null && document.activeElement.closest('#cover') !== null &&
      (document.activeElement.tagName === 'INPUT' || document.activeElement.tagName === 'SELECT')) {
    return;
  }
  let html = '';
  if (s.settings.bad_link) {
    // A guest link that doesn't check out: said, never HOME in silence.
    html = '<div class="card"><span class="kicker">Invite link</span><h2>This invite link doesn\'t work</h2>' +
           '<small>It\'s cut short or mistyped. Ask the host for a new one.</small>' +
           '<div class="row"><button class="btn primary wide" data-act="bad_link_ok">OK</button></div></div>';
  } else if (piccoletto_shell.join_link !== '' && s.screen !== 'remote_play') {
    html = piccoletto_join_card(s);
  } else if (s.settings.first_start && !piccoletto_shell.first_start_later && (s.screen === 'home' || s.screen === 'first_start')) {
    html = piccoletto_first_start_card(s);
  } else if (s.screen === 'gamepad') {
    const port = s.link.port;
    html = '<div class="card"><span class="kicker">Gamepad</span><h2>' + multitap_sidebar_escape(s.link.host) + '</h2>' +
           '<div class="facts"><span>' + piccoletto_port_lights(port) + '</span><span>' +
           (s.link.state === 'ready' ? (port >= 0 ? 'Port ' + (port + 1) : 'No port yet: press START') + ' · ' + s.link.ping_ms + ' ms'
                                     : 'Connecting…') + '</span></div>' +
           '<small>This browser is a pad for the game on ' + multitap_sidebar_escape(s.link.host) +
           '\'s own screen. The keyboard and any gamepad play; on a touch screen, the pad below.</small>' +
           '<div class="row"><button class="btn wide" data-act="menu">Quick menu</button></div></div>';
  } else if (s.screen !== 'remote_play') {
    html = piccoletto_home_card(s);
  }
  if (cover.dataset.html !== html) {
    cover.dataset.html = html;
    cover.innerHTML = html;
  }
}

function piccoletto_home_card(s) {
  if (!s.network) {
    return '<div class="card"><span class="kicker">piccoletto</span><h2>No network</h2>' +
           '<small>This browser couldn\'t start piccoletto\'s network. Reload the page to try again.</small></div>';
  }
  const host = piccoletto_selected_host();
  if (host === null) {
    return '<div class="card"><span class="kicker">piccoletto</span><h2>Pair a piccolo</h2>' +
           '<small>piccoletto is a pad and a screen for piccolo. Pair this browser with one: generate a code here, ' +
           'and on the piccolo open PAIR and choose ENTER A CODE. Or enter a code the piccolo generates.</small>' +
           '<div class="row"><button class="btn primary wide" data-act="pair">Pair</button></div></div>';
  }
  let html = '<div class="card"><h2>' + multitap_sidebar_escape(host.name) + '</h2>' +
             '<div class="facts"><span><span class="lamp' + (host.online || host.internet ? ' on' : '') + '"></span>' +
             multitap_sidebar_escape(host.kind) + ': ' + piccoletto_host_where(host) + '</span>';
  if (host.down_kbps > 0) {
    html += '<span>' + Math.round(host.down_kbps / 1000) + ' Mbit/s down</span>';
  }
  html += '</div>';
  if (s.link.state === 'failed' && s.link.refusal !== '') {
    html += '<span class="bad">' + multitap_sidebar_escape(s.link.refusal) + '</span>';
  }
  html += '<div class="row">';
  if (host.remote_play) {
    html += '<button class="btn primary wide" data-act="remote">Remote play</button>';
  }
  if (host.gamepad) {
    html += '<button class="btn wide' + (host.remote_play ? '' : ' primary') + '" data-act="gamepad">Gamepad</button>';
  }
  html += '</div>';
  html += '<small>You can switch hosts or pair more hosts in the main menu.</small></div>';
  return html;
}

// The first start (once, in place of "Pair a piccolo", which follows it):
// the name and THEME, in the page's sentence case (mockup
// piccoletto-first-start). START sends them, then says it's done.
function piccoletto_first_start_card(s) {
  return '<div class="card"><span class="kicker">piccoletto</span><h2>Welcome</h2>' +
         '<small>piccoletto is a pad and a screen for piccolo. First, a name and a theme for this browser.</small>' +
         '<span class="hint">This browser\'s name (how piccolo shows it)</span>' + piccoletto_name_field('first-name', s.settings.name) +
         '<span class="hint">Theme</span>' + piccoletto_theme_select('first-theme', s) +
         '<div class="row"><button class="btn primary wide" data-act="first_start">Start</button></div>' +
         '<small>You can change both later in ☰, under Local.</small></div>';
}

// A guest link (#join=...): what it is, the player's name (Andrés's words,
// 2026-12-25; for this visit only, since it says nothing is saved), then
// JOIN (a click: the browser lets the game's sound play after one).
function piccoletto_join_card(s) {
  let html = '<div class="card"><span class="kicker">piccoletto</span><h2>You have been invited to a game</h2>' +
             '<small>No pairing, no setup, and nothing is saved locally. You can watch, and play the game if there is a free slot.</small>' +
             '<span class="hint">Enter your name (the other players will see this name)</span>' +
             piccoletto_name_field('join-name', s.settings.user_name, s.settings.name);
  if (s.guest.full) {
    html += '<span class="bad">The session is full. A seat frees up when someone leaves.</span>';
  } else if (s.link.state === 'failed' && s.link.refusal !== '') {
    html += '<span class="bad">' + multitap_sidebar_escape(s.link.refusal) + '</span>';
  }
  html += '<div class="row"><button class="btn primary wide" data-act="join">Join</button></div></div>';
  return html;
}

function piccoletto_render_picture(s) {
  const streaming = s.screen === 'remote_play';
  const why = document.getElementById('why');
  let reason = '';
  // (A guest's failure shows over a picture too: the app clears it then, but not at once.)
  if (streaming && (!s.link.picture || (s.guest.on && s.link.state === 'failed'))) {
    if (s.guest.on && s.link.state === 'connecting' && s.guest.asking) {
      // (The seconds are written below: Cancel stays the same button while they count.)
      reason = 'Waiting for ' + multitap_sidebar_escape(s.guest.host || 'the host') +
               ' to accept, <span id="ask-left"></span> seconds left.<br><br><button class="btn" data-act="home">Cancel</button>';
    } else if (s.guest.on && s.link.state === 'connecting') {
      reason = 'Joining ' + piccoletto_wait_lights();
    } else if (s.guest.on && s.link.state === 'failed') {
      // KICK at the host: Removed and why; OK goes home, as the session's end.
      reason = (s.guest.kicked ? '<b>Removed</b><br>' : '') + multitap_sidebar_escape(s.link.refusal || 'Couldn\'t join') +
               '<br><br><button class="btn" data-act="home">OK</button>';
    } else {
      reason = multitap_sidebar_escape(s.link.status || '');
    }
  }
  why.hidden = reason === '';
  if (why.dataset.html !== reason) {
    why.dataset.html = reason;
    why.innerHTML = reason;
  }
  const left = document.getElementById('ask-left');
  if (left !== null) {
    left.textContent = s.guest.asking_left;
  }
}

// --- REMOTE PLAY's HUD ----------------------------------------------------------
// The square and the card are frontends-common's multitap-hud.js. The square
// always shows how the connection is; a tap on it turns STATISTICS off, or back
// to its last level. The card's lines are the app's (remote_hud.cpp), by level.
const PICCOLETTO_STATISTICS = ['Off', 'FPS', 'Detailed', 'Timing'];   // STATISTICS_* (piccoletto_settings.h)
const PICCOLETTO_STATISTICS_FPS = 1;
const PICCOLETTO_STATISTICS_TIMING = 3;

// Which side holds the stream back (stream_stats.h), TIMING's last line.
const PICCOLETTO_LIMITS = {
  '': { text: 'Waiting for the host', tone: '' },
  none: { text: 'The game is at full speed', tone: 'good' },
  host: { text: 'The host is slow', tone: 'warn' },
  network: { text: 'The network is slow', tone: 'warn' },
};

// The connection's bars, 4..1, and 0 while it isn't ready.
function piccoletto_hud_bars(link) {
  if (link.state !== 'ready') {
    return 0;
  }
  let fps_share = 1;
  if (link.streaming && link.host_known && link.host_sent_fps > 0) {
    fps_share = link.fps / link.host_sent_fps;
  }
  for (const level of PICCOLETTO_HUD_LEVELS) {
    if (link.ping_ms < level.ping_ms && link.loss < level.loss && fps_share >= level.fps_share) {
      return level.bars;
    }
  }
  return 1;
}

function piccoletto_hud_tone(bars) {
  return bars >= 4 ? 'good' : (bars === 3 ? 'warn' : 'bad');
}

// The card's first line: who this is on the host.
function piccoletto_hud_who(s) {
  if (s.guest.on) {
    return s.guest.play && s.guest.port >= 0 ? 'Guest · port ' + (s.guest.port + 1) : 'Watching';
  }
  if (s.link.watch_only) {
    return 'Watching';   // this host gave REMOTE PLAY without GAMEPAD
  }
  return s.link.port >= 0 ? 'Port ' + (s.link.port + 1) : 'No port yet';
}

function piccoletto_render_hud(s) {
  if (s.screen !== 'remote_play') {
    multitap_hud_show({ bars: null, shown: false, html: '' });
    return;
  }
  const l = s.link;
  const bars = piccoletto_hud_bars(l);
  const port = s.guest.on ? (s.guest.play ? s.guest.port : -1) : (l.watch_only ? -1 : l.port);
  let ping = '…';
  let rate = '…';
  if (l.state === 'ready') {
    const loss = l.loss * 100;
    ping = l.ping_ms + ' ms · ' + (loss < 0.05 ? '0' : loss.toFixed(1)) + '% loss';
    rate = l.fps + ' fps · ' + (l.kbps / 1000).toFixed(1) + ' Mbps';
  }
  const tone = bars > 0 ? piccoletto_hud_tone(bars) : '';
  const level = s.settings.statistics;
  if (level <= PICCOLETTO_STATISTICS_FPS) {
    const fps = l.state === 'ready' && l.streaming ? l.fps + ' fps' : '…';
    multitap_hud_show({ bars: bars, shown: level === PICCOLETTO_STATISTICS_FPS,
                        html: '<span class="ln ' + tone + '">' + multitap_hud_bars(bars) + fps + '</span>' });
    return;
  }
  const streaming = l.state === 'ready' && l.streaming;
  const timing = level === PICCOLETTO_STATISTICS_TIMING && streaming;
  multitap_hud_show({
    bars: bars, shown: true, trouble: timing && (l.limit === 'host' || l.limit === 'network'),
    html: '<span class="who"><span class="leds">' + piccoletto_hud_leds(port) + '</span>' + multitap_sidebar_escape(piccoletto_hud_who(s)) + '</span>' +
          '<span class="ln ' + tone + '">' + multitap_hud_bars(bars) + multitap_sidebar_escape(ping) + '</span>' +
          '<span class="ln">' + multitap_sidebar_escape(rate) + '</span>' +
          (streaming ? piccoletto_hud_losses(l) + '<span class="ln">Renderer ' + multitap_sidebar_escape(l.renderer) + '</span>' : '') + (timing ? piccoletto_hud_timing(l) : ''),
  });
}

// Lost frames and audio gaps: a line only while there are any.
function piccoletto_hud_losses(link) {
  const parts = [];
  if (link.lost > 0) {
    parts.push('Lost ' + link.lost);
  }
  if (link.audio_gaps > 0) {
    parts.push('Gaps ' + link.audio_gaps);
  }
  return parts.length > 0 ? '<span class="ln warn">' + parts.join(' · ') + '</span>' : '';
}

// TIMING's lines: the whole latency with its graph (not known from an older
// piccolo, or only watching), this browser's decoding, the host's last second, and which side is slow.
function piccoletto_hud_timing(link) {
  const line = function (text) {
    return '<span class="ln">' + text + '</span>';
  };
  const latency = link.latency_ms > 0
    ? line('Total latency ' + link.latency_ms.toFixed(0) + ' ms') +
      multitap_hud_graph({ columns: link.latency_columns, label: 'The last second', period: link.latency_ms.toFixed(0) + ' ms' })
    : '';
  const here = latency + line('Decode ' + (link.decode_us / 1000).toFixed(2) + ' ms · dropped ' + link.not_shown);
  if (!link.host_known) {
    return here + line('An older piccolo, no numbers');
  }
  const limit = PICCOLETTO_LIMITS[link.limit] || PICCOLETTO_LIMITS[''];
  return here + line('Host ' + link.host_game_fps.toFixed(1) + ' fps · sent ' + link.host_sent_fps.toFixed(1)) +
         line('Code ' + (link.host_code_us / 1000).toFixed(2) + ' ms · skipped ' + link.host_skipped) +
         '<span class="ln ' + limit.tone + '">' + limit.text + '</span>';
}

// The four port lights without numbers (the card is small), the port's lit.
function piccoletto_hud_leds(port) {
  let html = '';
  for (let i = 0; i < 4; i++) {
    html += '<i class="' + (i === port ? 'on' : '') + '"></i>';
  }
  return html;
}

// STATISTICS off, or its last level again.
function piccoletto_hud_toggle() {
  const s = piccoletto_shell.state;
  if (s !== null) {
    piccoletto_cmd(PICCOLETTO_CMD.set_stats, s.settings.statistics > 0 ? 0 : s.settings.statistics_shown);
  }
}

function piccoletto_hud_start() {
  multitap_hud_start({ title: 'Statistics', storage_key: PICCOLETTO_HUD_PLACE_KEY, on_toggle: piccoletto_hud_toggle });
}

// --- SETTINGS and PAIR: the sidebar ---------------------------------------------------
// SETTINGS is one page, its settings at once: the hosts and what is this
// browser's own (Local), with PAIR on top. PAIR has the sidebar to itself.
// The quick menu is in the same sidebar: one stack (Andrés, 2026-12-18).
// During a game the same SETTINGS come from the quick menu ("\u2039" goes back
// to it), with REMOTE PLAY's picture; a guest has no hosts there.

function piccoletto_playing(s) {
  return s.screen === 'gamepad' || s.screen === 'remote_play';
}

function piccoletto_render_pane(s) {
  if (!multitap_sidebar.open) {
    return;
  }
  if (piccoletto_shell.pane_page === 'menu') {
    piccoletto_show_menu(s);
    return;
  }
  if (piccoletto_shell.pane_page === 'pair') {
    multitap_sidebar_show({ title: 'Pair', back: true, action: null, html: piccoletto_pane_pair(s),
                            footer: 'The code is valid for 5 minutes' });
    return;
  }
  let rows = s.guest.on ? '' : piccoletto_pane_hosts(s);
  rows += '<li class="head">Local</li>' +
          piccoletto_setting('name-field', 'Name', piccoletto_name_field('name-field', s.settings.name)) +
          piccoletto_setting('user-name-field', 'Nickname', piccoletto_name_field('user-name-field', s.settings.user_name, s.settings.name)) +
          piccoletto_setting('theme-field', 'Theme', piccoletto_theme_select('theme-field', s)) +
          piccoletto_setting('vibrate-field', 'Vibration', piccoletto_list_select('vibrate-field', ['Off', 'On'], s.settings.vibrate ? 1 : 0));
  if (s.screen === 'remote_play') {
    rows += piccoletto_pane_picture(s);
  }
  multitap_sidebar_show({ title: 'piccoletto', back: piccoletto_playing(s), action: s.guest.on ? null : { label: 'Pair', act: 'pair' },
                          html: rows, footer: 'Settings stored in this browser' });
}

// REMOTE PLAY's picture, only while it plays (Andrés, 2026-12-18).
function piccoletto_pane_picture(s) {
  const row = function (id, label, labels, picked) {
    return piccoletto_setting(id, label, piccoletto_list_select(id, labels, picked));
  };
  return '<li class="head">Picture</li>' +
         row('scaling-field', 'Scaling', PICCOLETTO_SCALING, s.settings.scaling) +
         (s.settings.scaling === PICCOLETTO_SCALING_AUTO
           ? row('offscreen-field', 'Max offscreen', PICCOLETTO_OFFSCREEN, Math.round(s.settings.max_offscreen * 2)) : '') +
         row('filter-field', 'Filter', PICCOLETTO_FILTER, s.settings.filter) +
         row('profile-field', 'Color profile', PICCOLETTO_COLOR_PROFILE, s.settings.color_profile) +
         row('shader-field', 'Shader', s.settings.shaders, s.settings.shader) +
         row('pacing-field', 'Pacing', PICCOLETTO_PACING, s.settings.pacing) +
         row('statistics-field', 'Statistics', PICCOLETTO_STATISTICS, s.settings.statistics);
}

// Each host with its FORGET; one that can be reached, with its modes below.
function piccoletto_pane_hosts(s) {
  let rows = '<li class="head">Hosts</li>';
  if (s.hosts.length === 0) {
    rows += '<li><span class="hint">No hosts yet. Pair this browser with a piccolo.</span></li>';
  }
  // By name, as the app's own lists (Andrés, 2026-12-25); `i` stays its place in the state.
  const by_name = s.hosts.map(function (host, i) { return i; });
  by_name.sort(function (a, b) {
    return s.hosts[a].name.localeCompare(s.hosts[b].name, undefined, { sensitivity: 'base' }) || a - b;
  });
  by_name.forEach(function (i) {
    const host = s.hosts[i];
    const reachable = host.online || host.internet;
    const where = host.measuring ? 'Measuring…' : (host.online ? '' : piccoletto_host_where(host));
    rows += '<li class="wrap" data-select="' + i + '"><span class="lamp' + (reachable ? ' on' : '') + '"></span>' +
            '<span class="name">' + multitap_sidebar_escape(host.name) + '</span><span class="size">' + where + '</span>' +
            '<button type="button" class="small" data-forget="' + i + '">' + (piccoletto_shell.forget_asked === i ? 'Sure?' : 'Forget') + '</button>';
    if (reachable && (host.remote_play || host.gamepad)) {
      rows += '<span class="pair">' +
              (host.remote_play ? '<button type="button" class="small go" data-play="' + i + '">Remote play</button>' : '') +
              (host.gamepad ? '<button type="button" class="small" data-pad="' + i + '">Gamepad</button>' : '') + '</span>';
    }
    rows += '</li>';
  });
  return rows;
}

function piccoletto_code_text(code) {
  return code.length === 9 ? code.slice(0, 3) + ' ' + code.slice(3, 6) + ' ' + code.slice(6) : code;
}

// A paired device and what it lets this browser use (both modes' last step).
function piccoletto_pair_done(p) {
  return '<li class="head">Paired</li><li><span class="lamp on"></span><span class="name">' + multitap_sidebar_escape(p.done_name) +
         '</span><span class="size">' + multitap_sidebar_escape(p.done_kind) + '</span></li>' +
         '<li class="head">Permissions granted on ' + multitap_sidebar_escape(p.done_name) + '</li>' +
         '<li class="block"><span class="name" style="white-space:normal">' + multitap_sidebar_escape(p.done_granted) + '</span>' +
         '<button class="btn primary" data-act="pair_done">Done</button></li>';
}

// PAIR (the pairing v3 page): ENTER A CODE types the code a device shows;
// GENERATE A CODE shows one for a piccolo to type. This browser never
// grants anything: it only shows what it was given.
function piccoletto_pane_pair(s) {
  if (s.screen !== 'pair') {
    return '<li class="block"><button class="btn primary" data-act="pair">Start pairing</button>' +
           '<span class="hint">Enter a code that a piccolo generates, or generate one for the piccolo.</span></li>';
  }
  const p = s.pair;
  const busy_device = p.mode === 'device' && p.step === 'typing';
  const busy_code = p.mode === 'code' && p.code_step === 'showing';
  let rows = '<li class="block"><span style="display:flex;gap:6px">' +
             '<button class="btn wide' + (p.mode === 'device' ? ' primary' : '') + '" data-act="pair_mode_device"' +
             (busy_code ? ' disabled' : '') + '>Enter a code</button>' +
             '<button class="btn wide' + (p.mode === 'code' ? ' primary' : '') + '" data-act="pair_mode_code"' +
             (busy_device ? ' disabled' : '') + '>Generate a code</button></span></li>';
  const error = (p.error !== '' ? '<li class="block"><span class="hint bad">' + multitap_sidebar_escape(p.error) + '</span></li>' : '') +
    (p.paired_unreadable ? '<li class="block"><span class="hint bad">Paired list unreadable: pairings aren\'t saved.</span></li>' : '');
  if (p.mode === 'device') {
    if (p.step === 'done') {
      return rows + piccoletto_pair_done(p);
    }
    if (p.step === 'list' && p.found.length > 0) {
      rows += '<li class="head">Discover devices</li>';
      p.found.forEach(function (found, i) {
        rows += '<li><span class="lamp on"></span><span class="name">' + multitap_sidebar_escape(found.name) + '</span>' +
                '<span class="size">' + multitap_sidebar_escape(found.kind) + '</span>' +
                '<button type="button" class="small go" data-pairlan="' + i + '"' + (found.paired ? ' disabled' : '') + '>Pair</button></li>';
      });
    }
    const who = p.host !== '' ? p.host : 'the other device';
    rows += (p.step === 'typing' && !p.internet ? '<li class="head">Type the code shown on ' + multitap_sidebar_escape(who) + '</li>' : '') +
            '<li class="block"><span style="display:flex;gap:4px"><input class="field" id="pair-code" inputmode="numeric" maxlength="9" ' +
            'autocomplete="off" placeholder="9 digits"' + (p.checking ? ' disabled' : '') + '>' +
            '<button type="button" class="small go" data-act="pair_enter"' +
            (p.checking || (p.step === 'typing' && !p.code_ready) ? ' disabled' : '') + '>Pair</button></span>';
    if (p.wrong) {
      rows += '<span class="hint bad">Incorrect code, type the new one.</span>';
    }
    if (p.step !== 'typing') {
      rows += '<span class="hint">The code that a piccolo generates in PAIR.</span>';
    }
    rows += '</li>';
    if (p.step === 'typing' && (!p.code_ready || p.checking)) {
      rows += '<li>' + piccoletto_wait_lights() + '<span class="name">Waiting for ' + multitap_sidebar_escape(who) + '</span></li>';
    }
    rows += error;
    if (p.step === 'typing') {
      rows += '<li class="block"><button class="btn" data-act="pair_cancel">Cancel</button></li>';
    }
    return rows;
  }
  if (p.code_step === 'done') {
    return rows + piccoletto_pair_done(p);
  }
  if (p.code_step === 'starting') {
    if (p.error !== '') {
      return rows + error + '<li class="block"><button class="btn primary" data-act="pair_mode_code">Try again</button></li>';
    }
    return rows + '<li>' + piccoletto_wait_lights() + '<span class="name">Making a code</span></li>';
  }
  return rows + '<li class="block"><span class="bigcode">' +
         multitap_sidebar_escape(piccoletto_code_text(p.code)) + '</span>' +
         '<span class="hint">Type this code on the other device: open PAIR there and choose ENTER A CODE. It works across the internet.</span>' +
         '<span style="display:flex;gap:6px"><button class="btn wide" data-act="copy">Copy</button>' +
         (navigator.share ? '<button class="btn wide" data-act="share">Send…</button>' : '') + '</span></li>' +
         '<li>' + piccoletto_wait_lights() + '<span class="name">Waiting for the other device</span></li>' +
         '<li class="block"><button class="btn" data-act="pair_cancel">Cancel</button></li>';
}

// --- the quick menu ------------------------------------------------------------------

// The app opens and closes its quick menu too (Esc, holding START): the
// sidebar follows each change. Not the value itself, which is one read behind
// what the page has just asked for.
function piccoletto_follow_menu(s) {
  const menu = s.menu && piccoletto_playing(s);
  if (menu === piccoletto_shell.menu) {
    return;
  }
  piccoletto_shell.menu = menu;
  if (menu) {
    piccoletto_shell.pane_page = 'menu';
    multitap_sidebar_set_open(true);
    if (piccoletto_shell.tab === 'devices') {
      piccoletto_cmd(PICCOLETTO_CMD.devices, 1);   // closing the menu stopped the list
    }
  } else if (piccoletto_shell.pane_page === 'menu') {
    multitap_sidebar_set_open(false);
  }
}

// The sidebar's first page during a game: the host's name, the tabs and, under
// them, SETTINGS (the next page of the stack).
function piccoletto_show_menu(s) {
  const tabs = [{ id: 'play', label: 'Play' }];
  if (s.screen === 'remote_play') {
    tabs.push({ id: 'picture', label: 'Picture' });
  }
  if (!s.guest.on && s.link.full) {
    tabs.push({ id: 'devices', label: 'Devices' });
  }
  if (!s.guest.on) {
    tabs.push({ id: 'host', label: 'Host' });
  }
  if (!tabs.some(function (tab) { return tab.id === piccoletto_shell.tab; })) {
    piccoletto_shell.tab = 'play';
  }
  multitap_sidebar_show({
    title: s.link.host !== '' ? s.link.host : 'Quick menu',
    sub: (s.screen === 'remote_play' ? 'Remote play' : 'Gamepad') + (s.link.state === 'ready' ? ' · ' + s.link.ping_ms + ' ms' : ''),
    back: false, action: null, side: true, tabs: tabs, tab: piccoletto_shell.tab,
    links: [{ label: 'Settings', act: 'settings' }, { label: 'Close', act: 'resume' }],
    clear: piccoletto_shell.tab === 'picture',   // the picture in view while it changes
    html: piccoletto_menu_body(s), footer: '',
  });
}

function piccoletto_menu_body(s) {
  const tab = piccoletto_shell.tab;
  const host = multitap_sidebar_escape(s.link.host);
  if (tab === 'picture') {
    return piccoletto_pane_picture(s);   // the same rows as in SETTINGS
  }
  if (tab === 'devices') {
    return '<li class="block"><span class="hint">Who plays on ' + host + '\'s ports. Tap a device, then Move here.</span>' +
           piccoletto_ports(s) + '</li>';
  }
  if (tab === 'host') {
    const kbps = s.link.kbps > 0 ? (s.link.kbps / 1000).toFixed(1) + ' Mbit/s' : '-';
    return '<li><span class="lamp' + (s.link.state === 'ready' ? ' on' : '') + '"></span><span class="name">' +
           multitap_sidebar_escape(s.link.state) + '</span></li><li class="block"><dl class="stats"><dt>Ping</dt><dd>' + s.link.ping_ms + ' ms</dd>' +
           '<dt>Loss</dt><dd>' + (s.link.loss * 100).toFixed(1) + '%</dd>' +
           (s.screen === 'remote_play' ? '<dt>Picture</dt><dd>' + s.link.fps + ' fps · ' + kbps + '</dd><dt>Lost frames</dt><dd>' + s.link.lost + '</dd>' +
                                         '<dt>Audio gaps</dt><dd>' + s.link.audio_gaps + '</dd>' : '') +
           (s.link.delay_ms >= 0 ? '<dt>Host\'s frame delay</dt><dd>' + s.link.delay_ms + ' ms</dd>' : '') +
           '<dt>Port</dt><dd>' + (s.link.port >= 0 ? s.link.port + 1 : '-') + '</dd></dl>' +
           '<button type="button" class="item" data-act="measure"><span class="grow">Measure the speed again</span></button></li>';
  }
  let html = '<li class="block"><button type="button" class="item primary" data-act="resume"><span class="grow">Resume</span></button>';
  if (!s.guest.on) {
    if (s.screen === 'remote_play') {
      html += '<button type="button" class="item" data-act="gamepad"><span class="grow">Switch to gamepad</span></button>';
    } else if (s.link.remote_play) {
      html += '<button type="button" class="item" data-act="remote"><span class="grow">Switch to remote play</span></button>';
    }
    if (s.screen === 'remote_play' && s.link.streaming) {
      if (!s.link.headless_on) {
        html += '<button type="button" class="item" data-act="headless_on"><span class="grow">Go headless<small>' + host + '\'s window hides; only you see the game</small></span></button>';
      } else if (s.link.headless_yours) {
        html += '<button type="button" class="item" data-act="headless_off"><span class="grow">Play on ' + host + '<small>Its window comes back</small></span></button>';
      }
    }
    if (s.screen === 'remote_play') {
      html += '<button type="button" class="item' + (s.settings.statistics > 0 ? ' on' : '') + '" data-act="stats" aria-pressed="' +
              (s.settings.statistics > 0 ? 'true' : 'false') + '"><span class="radio"></span><span class="grow">Statistics</span></button>';
    }
    if (s.link.pause_offered) {
      html += '<button type="button" class="item" data-act="pause"><span class="grow">' + (s.link.paused ? 'Resume the game' : 'Pause the game') + '</span></button>';
    }
  }
  html += '<button type="button" class="item leave" data-act="home"><span class="grow">Leave</span></button></li>';
  return html;
}

// DEVICES: retroui's ports board, as the page draws it.
function piccoletto_ports(s) {
  if (!s.devices.known) {
    return '<span class="hint">Asking ' + multitap_sidebar_escape(s.link.host) + '…</span>';
  }
  let ports = 4;
  for (const device of s.devices.list) {
    for (let bit = 0; bit < 8; bit++) {
      if ((device.ports & (1 << bit)) !== 0) {
        ports = Math.max(ports, bit + 1);
      }
    }
  }
  const picked = piccoletto_shell.picked;
  let html = '';
  const port_row = function (port, label) {
    let devs = '';
    s.devices.list.forEach(function (device, i) {
      const here = port < 0 ? device.ports === 0 : (device.ports & (1 << port)) !== 0;
      if (here) {
        devs += '<button type="button" class="dev' + (device.owner === 'yours' ? ' yours' : '') + (picked === i ? ' picked' : '') +
                '" data-device="' + i + '">' + multitap_sidebar_escape(device.name) + (device.owner === 'yours' ? ' (you)' : '') + '</button>';
      }
    });
    const move = picked >= 0 && picked < s.devices.list.length &&
                 !(port < 0 ? s.devices.list[picked].ports === 0 : (s.devices.list[picked].ports & (1 << port)) !== 0);
    return '<div class="port"><span class="n">' + label + '</span><span class="devs">' + (devs || '<span class="none">Nobody</span>') + '</span>' +
           (move ? '<button type="button" class="move" data-moveto="' + port + '">Move here</button>' : '') + '</div>';
  };
  for (let port = 0; port < ports; port++) {
    html += port_row(port, String(port + 1));
  }
  html += port_row(-1, '–');
  return html;
}

// A preset too slow for this browser: KEEP / REVERT (frontends-common's shader_check).
function piccoletto_render_sheet(s) {
  const sheet = document.getElementById('sheet');
  const asking = s.screen === 'remote_play' && s.shader_check.asking;
  sheet.hidden = !asking;
  if (!asking) {
    sheet.dataset.html = '';
    return;
  }
  const html = '<div class="card"><span class="kicker">Shader</span><h2>Too slow here</h2>' +
               '<small>' + multitap_sidebar_escape(s.shader_check.name) + ' runs at ' + s.shader_check.fps.toFixed(0) + ' fps; the screen needs ' +
               s.shader_check.target.toFixed(0) + '.</small><div class="row"><button class="btn wide" data-act="keep">Keep it</button>' +
               '<button class="btn primary wide" data-act="revert">Go back</button></div></div>';
  if (sheet.dataset.html !== html) {
    sheet.dataset.html = html;
    sheet.innerHTML = html;
  }
}

// --- what a click does ------------------------------------------------------------------

function piccoletto_go(screen) {
  piccoletto_cmd(PICCOLETTO_CMD.go, PICCOLETTO_SCREEN[screen]);
}

function piccoletto_open_pane(page) {
  multitap_sidebar_set_open(true);
  piccoletto_shell.pane_page = page;
  const s = piccoletto_shell.state;
  if (page === 'pair' && s !== null && s.screen !== 'pair') {
    piccoletto_go('pair');
  } else if (page !== 'pair' && s !== null && s.screen === 'pair') {
    piccoletto_go('home');   // leaving PAIR stops a pairing that's still running (the app's go_to)
  }
  piccoletto_shell.text = '';
  if (s !== null) {
    piccoletto_render();
  }
}

// The quick menu, the first page of the stack during a game.
function piccoletto_open_menu() {
  piccoletto_shell.pane_page = 'menu';
  multitap_sidebar_set_open(true);
  piccoletto_cmd(PICCOLETTO_CMD.menu, 1);
  if (piccoletto_shell.state !== null) {
    piccoletto_render();
  }
}

function piccoletto_close_pane() {
  multitap_sidebar_set_open(false);
  if (piccoletto_shell.pane_page === 'menu') {
    piccoletto_cmd(PICCOLETTO_CMD.menu, 0);
  }
  const s = piccoletto_shell.state;
  if (s !== null && s.screen === 'pair') {
    piccoletto_go('home');
  }
}

// "\u2039": PAIR goes back to SETTINGS, and SETTINGS during a game to the quick menu.
function piccoletto_back_pane() {
  if (piccoletto_shell.pane_page === 'pair') {
    piccoletto_open_pane('settings');
  } else {
    piccoletto_open_menu();
  }
}

// A mode starts from the sidebar: one that covers the page gets out of its way.
function piccoletto_play(screen) {
  if (piccoletto_shell.pane_page === 'menu' || multitap_sidebar_is_over()) {
    piccoletto_close_pane();
  }
  piccoletto_go(screen);
}

async function piccoletto_copy(text) {
  try {
    await navigator.clipboard.writeText(text);
  } catch (error) {
    console.log('Copy: ' + error.message);
  }
}

function piccoletto_code_message() {
  const code = piccoletto_shell.state.pair.code;
  return 'piccoletto pairing code: ' + piccoletto_code_text(code) +
         '. On the piccolo, open PAIR and choose ENTER A CODE.';
}

function piccoletto_act(name) {
  const s = piccoletto_shell.state;
  switch (name) {
    case 'pair': piccoletto_open_pane('pair'); break;
    case 'remote': piccoletto_play('remote_play'); break;
    case 'gamepad': piccoletto_play('gamepad'); break;
    case 'home': piccoletto_go('home'); break;
    case 'menu': piccoletto_open_menu(); break;
    case 'resume': piccoletto_close_pane(); break;
    case 'settings': piccoletto_cmd(PICCOLETTO_CMD.menu, 0); piccoletto_open_pane('settings'); break;   // the game goes on under it
    case 'headless_on': piccoletto_cmd(PICCOLETTO_CMD.headless, 1); break;
    case 'headless_off': piccoletto_cmd(PICCOLETTO_CMD.headless, 0); break;
    case 'pause': piccoletto_cmd(PICCOLETTO_CMD.pause); break;
    case 'measure': piccoletto_cmd(PICCOLETTO_CMD.measure, s.selected, 0, piccoletto_host_name(s.selected)); break;
    case 'pair_enter': {
      const field = document.getElementById('pair-code');
      const code = field !== null ? field.value.replace(/[^0-9]/g, '') : '';
      if (code.length === 9) {
        piccoletto_cmd(PICCOLETTO_CMD.pair_enter, 0, 0, code);
        field.value = '';
        field.blur();
      }
      break;
    }
    case 'pair_mode_device': piccoletto_cmd(PICCOLETTO_CMD.pair_mode, 0); break;
    case 'pair_mode_code': piccoletto_cmd(PICCOLETTO_CMD.pair_mode, 1); break;
    case 'pair_cancel': piccoletto_cmd(PICCOLETTO_CMD.pair_cancel); break;
    case 'pair_done': piccoletto_cmd(PICCOLETTO_CMD.pair_done); multitap_sidebar_set_open(false); break;
    case 'copy': piccoletto_copy(piccoletto_code_message()); break;
    case 'share': navigator.share({ text: piccoletto_code_message() }).catch(function () {}); break;
    case 'stats': piccoletto_hud_toggle(); break;
    case 'bad_link_ok': piccoletto_cmd(PICCOLETTO_CMD.bad_link_ok); break;
    case 'keep': piccoletto_cmd(PICCOLETTO_CMD.shader_answer, 1); break;
    case 'revert': piccoletto_cmd(PICCOLETTO_CMD.shader_answer, 0); break;
    case 'first_start': {
      piccoletto_send_name('first-name');
      const theme = document.getElementById('first-theme');
      if (theme !== null) {
        piccoletto_cmd(PICCOLETTO_CMD.set_theme, Number(theme.value));
      }
      piccoletto_cmd(PICCOLETTO_CMD.first_start_done);
      if (document.activeElement !== null) {
        document.activeElement.blur();
      }
      break;
    }
    case 'join': {
      const name = document.getElementById('join-name');
      if (name !== null) {
        piccoletto_cmd(PICCOLETTO_CMD.set_user_name, 1, 0, name.value.trim());
      }
      piccoletto_cmd(PICCOLETTO_CMD.open_link, 0, 0, piccoletto_shell.join_link);
      piccoletto_shell.join_link = '';
      break;
    }
  }
}

function piccoletto_click(event) {
  const t = event.target.closest('[data-act],[data-tab],[data-select],[data-play],[data-pad],' +
                                 '[data-forget],[data-pairlan],[data-device],[data-moveto]');
  if (t === null) {
    return;
  }
  const d = t.dataset;
  if (d.forget !== undefined) {
    const i = Number(d.forget);
    if (piccoletto_shell.forget_asked === i) {
      piccoletto_cmd(PICCOLETTO_CMD.forget, i, 0, piccoletto_host_name(i));
      piccoletto_shell.forget_asked = -1;
    } else {
      piccoletto_shell.forget_asked = i;
    }
  } else if (d.play !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.select, Number(d.play), 0, piccoletto_host_name(Number(d.play)));
    piccoletto_play('remote_play');
  } else if (d.pad !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.select, Number(d.pad), 0, piccoletto_host_name(Number(d.pad)));
    piccoletto_play('gamepad');
  } else if (d.select !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.select, Number(d.select), 0, piccoletto_host_name(Number(d.select)));
  } else if (d.pairlan !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.pair_lan, Number(d.pairlan));
  } else if (d.tab !== undefined) {
    const was = piccoletto_shell.tab;
    piccoletto_shell.tab = d.tab;
    if (d.tab === 'devices' && was !== 'devices') {
      piccoletto_shell.picked = -1;
      piccoletto_cmd(PICCOLETTO_CMD.devices, 1);
    } else if (d.tab !== 'devices' && was === 'devices') {
      piccoletto_cmd(PICCOLETTO_CMD.devices, 0);
    }
  } else if (d.device !== undefined) {
    const i = Number(d.device);
    piccoletto_shell.picked = piccoletto_shell.picked === i ? -1 : i;
  } else if (d.moveto !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.move_device, piccoletto_shell.picked, Number(d.moveto),
                   piccoletto_device_name(piccoletto_shell.picked));
    piccoletto_shell.picked = -1;
  } else if (d.act !== undefined) {
    piccoletto_act(d.act);
  }
  piccoletto_shell.text = '';
  if (piccoletto_shell.state !== null) {
    piccoletto_render();
  }
  // Keys go to the app again (Esc, the keyboard as a pad), unless a field has them.
  if (document.activeElement === null || document.activeElement.tagName !== 'INPUT') {
    document.getElementById('canvas').focus();
  }
}

// The sidebar's lists, each with the command that takes its picked value.
const PICCOLETTO_LISTS = {
  'theme-field': PICCOLETTO_CMD.set_theme, 'vibrate-field': PICCOLETTO_CMD.set_vibrate, 'scaling-field': PICCOLETTO_CMD.set_scaling,
  'offscreen-field': PICCOLETTO_CMD.set_max_offscreen, 'filter-field': PICCOLETTO_CMD.set_filter,
  'profile-field': PICCOLETTO_CMD.set_color_profile, 'shader-field': PICCOLETTO_CMD.set_shader, 'pacing-field': PICCOLETTO_CMD.set_pacing,
  'statistics-field': PICCOLETTO_CMD.set_stats,
};

// A setting changed in the sidebar (the name once its field is left, or Enter).
function piccoletto_change(event) {
  const target = event.target;
  if (target === null) {
    return;
  }
  if (target.id === 'user-name-field') {
    piccoletto_cmd(PICCOLETTO_CMD.set_user_name, 0, 0, target.value.trim());   // (blank: no nickname)
  } else if (target.id === 'name-field') {
    piccoletto_send_name('name-field');
    multitap_sidebar_forget();   // (a blank name isn't taken: the field shows the kept one again)
    piccoletto_shell.text = '';
  } else if (PICCOLETTO_LISTS[target.id] !== undefined) {
    piccoletto_cmd(PICCOLETTO_LISTS[target.id], Number(target.value));
    document.getElementById('canvas').focus();   // the list isn't redrawn while a field has the focus
  }
}

// Before the module: a guest link in the address (#join=...) is kept for
// JOIN and taken out of the address (the app would join at once, before a
// click; a reload or a bookmark shouldn't keep the token either).
//
// With ?try=1 (the home page's Try now, in an iframe) the link is joined at
// once, without the card.
//
// With ?ui=app the page has no JOIN card: the link stays in the address for
// the app's own start (platform_start_link reads it from there).
function piccoletto_shell_start() {
  const hash = location.hash;
  const app_ui = location.search.indexOf('ui=app') >= 0;   // (platform_page_has_controls' own test)
  if (hash.toLowerCase().indexOf('join=') >= 0 && !app_ui) {   // (any case: the app reads it lowercased)
    piccoletto_shell.join_link = hash;
    piccoletto_shell.join_now = new URLSearchParams(location.search).get('try') === '1';
    history.replaceState(null, '', location.pathname + location.search);
  }
  // A link goes straight to its screen: the first start waits for the next plain start.
  piccoletto_shell.first_start_later = hash.length > 1;
  document.addEventListener('input', function (event) {
    const target = event.target;
    const max = piccoletto_shell.state !== null ? piccoletto_shell.state.settings.name_max : 0;
    if (target !== null && (target.id === 'name-field' || target.id === 'user-name-field' || target.id === 'first-name' ||
                            target.id === 'join-name')) {
      piccoletto_name_limit(target, max);
    }
  });
  document.addEventListener('change', piccoletto_change);
  document.addEventListener('click', piccoletto_click);
  // Typing in the page's fields isn't the keyboard as a pad: SDL listens on
  // the window, so their keys stop at the document.
  for (const type of ['keydown', 'keyup']) {
    document.addEventListener(type, function (event) {
      const target = event.target;
      if (target !== null && (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA')) {
        event.stopPropagation();
        // Enter in the code's field is PAIR (as the app's own screen).
        if (type === 'keydown' && event.key === 'Enter' && target.id === 'pair-code') {
          const pair = document.querySelector('[data-act="pair_enter"]');
          if (pair !== null && !pair.disabled) {
            piccoletto_act('pair_enter');
          }
        }
        // ... and in the name's field, done with it; in the first start card's, START (mockup: Enter is Start).
        if (type === 'keydown' && event.key === 'Enter' && (target.id === 'name-field' || target.id === 'user-name-field')) {
          target.blur();
        }
        if (type === 'keydown' && event.key === 'Enter' && target.id === 'first-name') {
          piccoletto_act('first_start');
          piccoletto_shell.text = '';
        }
      }
    });
  }
  multitap_sidebar_start({
    icons: 'strip-icons', game_icons: 'game-icons', stage: 'stage', sidebar: 'sidebar',
    on_open: function () { piccoletto_open_pane('settings'); },
    on_close: piccoletto_close_pane,
    on_back: piccoletto_back_pane,
    on_menu: piccoletto_open_menu,
  });
  piccoletto_hud_start();
  setInterval(piccoletto_poll, PICCOLETTO_POLL_MS);
}
