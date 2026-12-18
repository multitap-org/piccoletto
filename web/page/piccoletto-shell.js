// piccoletto's controls in the page (Andrés, 2026-11-22: "the app remains
// the same, the controls are outside"). The app runs as on a phone; this
// reads its state (piccoletto_web_state, src/ui/web_shell.h) about ten times a
// second and draws the strip, SETTINGS (a panel like piccolo's FILES), HOME's
// card, GAMEPAD, the quick menu and the guest's card from it. Everything the
// page does goes back as the app's own actions (piccoletto_web_command):
// the app keeps one path, and its state is the only truth.
// Mockups: piccolo-agents docs/mockups/piccoletto-web.

'use strict';

// web_shell.h's WebCommand.
const PICCOLETTO_CMD = {
  go: 0, select: 1, menu: 2, pair_enter: 3, pair_cancel: 4, pair_done: 5, forget: 6, measure: 7,
  set_name: 8, set_shader: 9, set_pacing: 10, set_vibrate: 11, headless: 12, pause: 13, devices: 14,
  move_device: 15, shader_answer: 16, open_link: 17, pair_lan: 18, pair_mode: 19, set_theme: 20, first_start_done: 21,
  set_stats: 22, bad_link_ok: 23,
};
const PICCOLETTO_SCREEN = { home: 0, pair: 1, gamepad: 2, remote_play: 3, settings: 4, debug: 5, first_start: 6 };
// The themes' names in the page's sentence case, by the app's keys (retroui's
// retro_ui_theme_key; the state's settings.themes says which are HD).
const PICCOLETTO_THEME_NAMES = {
  blue: 'Blue', purple: 'Atomic purple', zsnes: 'ZSNES', black: 'Black', gray8: '8-bit gray', red8: '8-bit red',
  gray16a: '16-bit gray A', gray16b: '16-bit gray B', xenon_white: 'Xenon white', acid_black: 'Acid black',
  dolphin_white: 'Dolphin white', dolphin_black: 'Dolphin black', gray32: '32-bit gray', monolith_black: 'Monolith black',
};
const PICCOLETTO_POLL_MS = 100;
const PICCOLETTO_PACING = ['Latency', 'Balanced', 'Smooth'];

const piccoletto_shell = {
  state: null,          // the app's, last read
  colors: '',           // the theme colors last put on the page (JSON)
  text: '',             // its JSON (redrawn only when it changes)
  active: false,        // the app has its web shell on (else ?ui=app: the page steps aside)
  pane_open: false,
  pane_page: 'hosts',   // root, hosts, pair, browser, remote
  tab: 'play',          // the quick menu's
  picked: -1,           // DEVICES: the device picked to move (index in the host's list)
  forget_asked: -1,     // a host whose FORGET was pressed once (pressed again: forgotten)
  vibrate_sent: null,   // the "Vibrate on press" value the HTML pad was last given
  join_link: '',        // a guest link the page was opened with, until JOIN
  first_start_later: false,   // opened with a link: the first start card waits for the next plain start
  wait_step: 0,         // the waiting lights' turn
};

function piccoletto_esc(text) {
  return String(text).replace(/[&<>"']/g, function (c) {
    return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', '\'': '&#39;' }[c];
  });
}

// A device's name as typed: at most `max` characters (the app's
// NET_DEVICE_NAME_TYPED_MAX, the state's settings.name_max), counted as
// characters, not UTF-16 units (maxlength counts those). Every name field.
function piccoletto_name_limit(field, max) {
  const characters = Array.from(field.value);
  if (max > 0 && characters.length > max) {
    field.value = characters.slice(0, max).join('');
  }
}

// A name field, as every card and panel has it.
function piccoletto_name_field(id, value) {
  return '<input class="field" id="' + id + '" autocomplete="off" value="' + piccoletto_esc(value) + '">';
}

// THEME's choices, sorted by name, " (HD)" after an HD theme's (as piccolo's THEME).
function piccoletto_theme_select(id, s) {
  const themes = s.settings.themes.map(function (theme, i) {
    return { index: i, name: (PICCOLETTO_THEME_NAMES[theme.key] || theme.key) + (theme.hd ? ' (HD)' : '') };
  });
  themes.sort(function (a, b) { return a.name < b.name ? -1 : (a.name > b.name ? 1 : 0); });
  let html = '<select class="field" id="' + id + '">';
  for (const theme of themes) {
    html += '<option value="' + theme.index + '"' + (theme.index === s.settings.theme ? ' selected' : '') + '>' +
            piccoletto_esc(theme.name) + '</option>';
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
  multitap_pad_set_allowed(modes && !(s.guest.on && !s.guest.play) && !s.link.watch_only);
  const aspect = s.screen === 'remote_play' && s.link.picture ? s.link.aspect : 0;
  multitap_page_game(modes, aspect);
  // PAIR lives in the panel: opening the app's PAIR opens it there.
  if (s.screen === 'pair' && (!piccoletto_shell.pane_open || piccoletto_shell.pane_page !== 'pair')) {
    piccoletto_shell.pane_open = true;
    piccoletto_shell.pane_page = 'pair';
  }
  piccoletto_apply_colors(s.settings.colors);
  piccoletto_render_strip(s);
  piccoletto_render_cover(s);
  piccoletto_render_picture(s);
  piccoletto_render_stats(s);
  piccoletto_render_pane(s);
  piccoletto_render_menu(s);
  piccoletto_render_sheet(s);
}

// REMOTE PLAY's STATS (the app's stream_stats.h, as the page draws it): both
// sides' last second over the top of the picture, and which side holds the
// stream back. Toggled from the quick menu (Show stats / Hide stats).
const PICCOLETTO_LIMITS = {
  '': 'Waiting for the host\'s numbers…',
  none: 'The game arrives at full speed',
  host: 'Slow: the host (its game runs below speed)',
  network: 'Slow: the network (frames don\'t arrive in time)',
};

function piccoletto_render_stats(s) {
  const box = document.getElementById('stats');
  const shown = s.screen === 'remote_play' && s.settings.stream_stats;
  box.hidden = !shown;
  if (!shown) {
    return;
  }
  const l = s.link;
  const here = 'Here ' + l.fps + ' fps · decode ' + (l.decode_us / 1000).toFixed(2) + ' ms · ping ' + l.ping_ms +
               ' ms · lost ' + l.lost + ' · dropped ' + l.not_shown;
  const host = l.host_known ? 'Host game ' + l.host_game_fps.toFixed(1) + ' fps · sent ' + l.host_sent_fps.toFixed(1) +
                              ' · code ' + (l.host_code_us / 1000).toFixed(2) + ' ms · skipped ' + l.host_skipped
                            : 'Host: no numbers (an older piccolo)';
  const limit = PICCOLETTO_LIMITS[l.limit] !== undefined ? PICCOLETTO_LIMITS[l.limit] : '';
  const html = '<b>Stats</b><br>' + piccoletto_esc(here) + '<br>' + piccoletto_esc(host) + '<br><span class="limit ' +
               piccoletto_esc(l.limit) + '">' + piccoletto_esc(limit) + '</span>';
  if (box.innerHTML !== html) {
    box.innerHTML = html;
  }
}

function piccoletto_render_strip(s) {
  const chip = document.getElementById('strip-host');
  const host = piccoletto_selected_host();
  chip.hidden = host === null;
  if (host !== null) {
    chip.innerHTML = '<span class="lamp' + (host.online || host.internet ? ' on' : '') + '"></span>' + piccoletto_esc(host.name);
  }
  document.getElementById('settings-open').classList.toggle('active', piccoletto_shell.pane_open);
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
    html = '<div class="card"><span class="kicker">Gamepad</span><h2>' + piccoletto_esc(s.link.host) + '</h2>' +
           '<div class="facts"><span>' + piccoletto_port_lights(port) + '</span><span>' +
           (s.link.state === 'ready' ? (port >= 0 ? 'Port ' + (port + 1) : 'No port yet: press START') + ' · ' + s.link.ping_ms + ' ms'
                                     : 'Connecting…') + '</span></div>' +
           '<small>This browser is a pad for the game on ' + piccoletto_esc(s.link.host) +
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
           '<small>piccoletto is a pad and a screen for piccolo. Pair this browser with one: generate a pairing code here, ' +
           'and on the piccolo type it in PAIR… &gt; PAIR A DEVICE &gt; ENTER A CODE. Or type a code the piccolo shows.</small>' +
           '<div class="row"><button class="btn primary wide" data-act="pair">Pair a device</button></div></div>';
  }
  let html = '<div class="card"><span class="kicker">Your host</span><h2>' + piccoletto_esc(host.name) + '</h2>' +
             '<div class="facts"><span><span class="lamp' + (host.online || host.internet ? ' on' : '') + '"></span>' +
             piccoletto_host_where(host) + '</span><span>' + piccoletto_esc(host.kind) + '</span>';
  if (host.down_kbps > 0) {
    html += '<span>' + Math.round(host.down_kbps / 1000) + ' Mbit/s down</span>';
  }
  html += '</div>';
  if (s.link.state === 'failed' && s.link.refusal !== '') {
    html += '<span class="bad">' + piccoletto_esc(s.link.refusal) + '</span>';
  }
  html += '<div class="row">';
  if (host.remote_play) {
    html += '<button class="btn primary wide" data-act="remote">Remote play</button>';
  }
  if (host.gamepad) {
    html += '<button class="btn wide' + (host.remote_play ? '' : ' primary') + '" data-act="gamepad">Gamepad</button>';
  }
  html += '</div>';
  html += '<small>' + (s.hosts.length > 1 ? 'Or pick another host in SETTINGS.' : 'More hosts: PAIR in the strip.') + '</small></div>';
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
         '<small>You can change both later in Settings › This browser.</small></div>';
}

// A guest link (#join=...): what it is, the name the host will see (a guest
// can name itself here too), then JOIN (a click: the browser lets the game's
// sound play after one).
function piccoletto_join_card(s) {
  let html = '<div class="card"><span class="kicker">You\'re invited to a game</span><h2>Join as a guest</h2>' +
             '<small>No pairing and nothing saved: you watch, and play when the host gave this link a seat and a port is free.</small>' +
             '<span class="hint">This browser\'s name (how piccolo shows it)</span>' + piccoletto_name_field('join-name', s.settings.name);
  if (s.guest.full) {
    html += '<span class="bad">The session is full. A seat frees up when someone leaves.</span>';
  } else if (s.link.state === 'failed' && s.link.refusal !== '') {
    html += '<span class="bad">' + piccoletto_esc(s.link.refusal) + '</span>';
  }
  html += '<div class="row"><button class="btn primary wide" data-act="join">Join</button></div></div>';
  return html;
}

function piccoletto_render_picture(s) {
  const streaming = s.screen === 'remote_play';
  const chip = document.getElementById('chip');
  const why = document.getElementById('why');
  const open = document.getElementById('menu-open');
  open.hidden = !(streaming || s.screen === 'gamepad');
  chip.hidden = !streaming;
  if (streaming) {
    let text = '<span class="lamp' + (s.link.state === 'ready' ? ' on' : '') + '"></span>';
    if (s.guest.on) {
      text += 'Guest · ' + (s.guest.play && s.guest.port >= 0 ? 'port ' + (s.guest.port + 1) : 'watching') + ' · ';
    } else if (s.link.watch_only) {
      text += 'Watching · ';   // this host gave REMOTE PLAY without GAMEPAD
    }
    text += piccoletto_esc(s.link.host);
    if (s.link.state === 'ready') {
      text += ' · ' + s.link.ping_ms + ' ms · ' + s.link.fps + ' fps';
    }
    chip.innerHTML = text;
  }
  let reason = '';
  // (A guest's failure shows over a picture too: the app clears it then, but not at once.)
  if (streaming && (!s.link.picture || (s.guest.on && s.link.state === 'failed'))) {
    if (s.guest.on && s.link.state === 'connecting') {
      reason = 'Joining ' + piccoletto_wait_lights();
    } else if (s.guest.on && s.link.state === 'failed') {
      // KICK at the host: Removed and why; OK goes home, as the session's end.
      reason = (s.guest.kicked ? '<b>Removed</b><br>' : '') + piccoletto_esc(s.link.refusal || 'Couldn\'t join') +
               '<br><br><button class="btn" data-act="home">OK</button>';
    } else {
      reason = piccoletto_esc(s.link.status || '');
    }
  }
  why.hidden = reason === '';
  if (why.dataset.html !== reason) {
    why.dataset.html = reason;
    why.innerHTML = reason;
  }
}

// --- SETTINGS: FILES' twin ---------------------------------------------------------

const PICCOLETTO_PANE_PATHS = { root: [], hosts: ['Hosts'], pair: ['Pair a device'], browser: ['This browser'], remote: ['Remote play'] };

function piccoletto_render_pane(s) {
  const pane = document.getElementById('pane');
  pane.classList.toggle('closed', !piccoletto_shell.pane_open);
  if (!piccoletto_shell.pane_open) {
    return;
  }
  const page = piccoletto_shell.pane_page;
  // Typing in a field: don't redraw it under the fingers.
  if (document.activeElement !== null && document.activeElement.closest('#pane-list') !== null &&
      document.activeElement.tagName === 'INPUT') {
    return;
  }
  let path = '<button class="plain" data-page="root">Settings</button>';
  for (const part of PICCOLETTO_PANE_PATHS[page]) {
    path += '<span>/</span><button class="plain" data-page="' + page + '">' + piccoletto_esc(part) + '</button>';
  }
  document.getElementById('pane-path').innerHTML = path;
  let rows = '';
  let footer = 'Saved in this browser';
  if (page === 'root') {
    rows = '<li class="folder" data-page="hosts"><span class="name">Hosts</span><span class="size">' + s.hosts.length + '</span></li>' +
           '<li class="folder" data-page="pair"><span class="name">Pair a device</span></li>' +
           '<li class="folder" data-page="browser"><span class="name">This browser</span></li>' +
           '<li class="folder" data-page="remote"><span class="name">Remote play</span></li>' +
           '<li><span class="name">piccoletto</span><span class="size">' + piccoletto_esc(s.version) + '</span></li>';
  } else if (page === 'hosts') {
    rows = piccoletto_pane_hosts(s);
    footer = s.hosts.length + ' paired';
  } else if (page === 'pair') {
    rows = piccoletto_pane_pair(s);
    footer = 'The code lives while this stays open';
  } else if (page === 'browser') {
    rows = '<li class="block"><span class="hint">This browser\'s name (how piccolo shows it)</span>' +
           '<span style="display:flex;gap:4px">' + piccoletto_name_field('name-field', s.settings.name) +
           '<span class="actions" style="visibility:visible"><button type="button" data-act="name">Save</button></span></span></li>' +
           '<li class="block"><span class="hint">Theme</span>' + piccoletto_theme_select('theme-field', s) + '</li>' +
           '<li class="choice' + (s.settings.vibrate ? ' on' : '') + '" data-act="vibrate"><span class="radio"></span><span class="name">Vibrate on press</span>' +
           '<span class="size">Phones</span></li>';
  } else {
    rows = '<li class="head">Shader</li>';
    s.settings.shaders.forEach(function (label, i) {
      rows += '<li class="choice' + (s.settings.shader === i ? ' on' : '') + '" data-shader="' + i + '"><span class="radio"></span>' +
              '<span class="name">' + piccoletto_esc(label) + '</span></li>';
    });
    rows += '<li class="head">Pacing</li>';
    PICCOLETTO_PACING.forEach(function (label, i) {
      rows += '<li class="choice' + (s.settings.pacing === i ? ' on' : '') + '" data-pacing="' + i + '"><span class="radio"></span>' +
              '<span class="name">' + label + '</span></li>';
    });
  }
  const list = document.getElementById('pane-list');
  if (list.dataset.html !== rows) {
    list.dataset.html = rows;
    list.innerHTML = rows;
  }
  document.getElementById('pane-footer').textContent = footer;
}

function piccoletto_pane_hosts(s) {
  let rows = '';
  s.hosts.forEach(function (host, i) {
    const picked = i === s.selected;
    rows += '<li class="' + (picked ? 'picked' : '') + '" data-select="' + i + '"><span class="lamp' + (host.online || host.internet ? ' on' : '') + '"></span>' +
            '<span class="name">' + piccoletto_esc(host.name) + '</span><span class="size">' +
            (host.measuring ? 'Measuring…' : piccoletto_host_where(host)) + '</span><span class="actions">';
    if (host.remote_play) {
      rows += '<button type="button" class="go" data-play="' + i + '">Play</button>';
    }
    if (host.gamepad) {
      rows += '<button type="button" data-pad="' + i + '">Pad</button>';
    }
    rows += '<button type="button" data-forget="' + i + '">' + (piccoletto_shell.forget_asked === i ? 'Sure?' : 'Forget') + '</button></span></li>';
  });
  rows += '<li class="folder" data-page="pair"><span class="name">+ Pair a device</span></li>';
  return rows;
}

function piccoletto_code_text(code) {
  return code.length === 9 ? code.slice(0, 3) + ' ' + code.slice(3, 6) + ' ' + code.slice(6) : code;
}

// A paired device and what it lets this browser use (both modes' last step).
function piccoletto_pair_done(p) {
  return '<li class="head">Paired</li><li><span class="lamp on"></span><span class="name">' + piccoletto_esc(p.done_name) +
         '</span><span class="size">' + piccoletto_esc(p.done_kind) + '</span></li>' +
         '<li class="head">Permissions granted on ' + piccoletto_esc(p.done_name) + '</li>' +
         '<li class="block"><span class="name" style="white-space:normal">' + piccoletto_esc(p.done_granted) + '</span>' +
         '<button class="btn primary" data-act="pair_done">Done</button></li>';
}

// PAIR (the pairing v3 page): PAIR A DEVICE types the code a device shows;
// GENERATE PAIRING CODE shows one for a piccolo to type. This browser never
// grants anything: it only shows what it was given.
function piccoletto_pane_pair(s) {
  if (s.screen !== 'pair') {
    return '<li class="block"><button class="btn primary" data-act="pair">Start pairing</button>' +
           '<span class="hint">Type a code a piccolo shows, or show one for the piccolo to type.</span></li>';
  }
  const p = s.pair;
  const busy_device = p.mode === 'device' && p.step === 'typing';
  const busy_code = p.mode === 'code' && p.code_step === 'showing';
  let rows = '<li class="block"><span style="display:flex;gap:6px">' +
             '<button class="btn wide' + (p.mode === 'device' ? ' primary' : '') + '" data-act="pair_mode_device"' +
             (busy_code ? ' disabled' : '') + '>Pair a device</button>' +
             '<button class="btn wide' + (p.mode === 'code' ? ' primary' : '') + '" data-act="pair_mode_code"' +
             (busy_device ? ' disabled' : '') + '>Generate pairing code</button></span></li>';
  const error = (p.error !== '' ? '<li class="block"><span class="hint" style="color:var(--accent)">' + piccoletto_esc(p.error) + '</span></li>' : '') +
    (p.paired_unreadable ? '<li class="block"><span class="hint" style="color:var(--accent)">Paired list unreadable: pairings aren\'t saved.</span></li>' : '');
  if (p.mode === 'device') {
    if (p.step === 'done') {
      return rows + piccoletto_pair_done(p);
    }
    if (p.step === 'list' && p.found.length > 0) {
      rows += '<li class="head">Discover devices</li>';
      p.found.forEach(function (found, i) {
        rows += '<li><span class="lamp on"></span><span class="name">' + piccoletto_esc(found.name) + '</span>' +
                '<span class="size">' + piccoletto_esc(found.kind) + '</span>' +
                '<span class="actions" style="visibility:visible"><button type="button" class="go" data-pairlan="' + i + '"' + (found.paired ? ' disabled' : '') + '>Pair</button></span></li>';
      });
    }
    const who = p.host !== '' ? p.host : 'the other device';
    rows += '<li class="head">' + (p.step === 'typing' && !p.internet ? 'Type the code shown on ' + piccoletto_esc(who) : 'Enter a code') + '</li>' +
            '<li class="block"><span style="display:flex;gap:4px"><input class="field" id="pair-code" inputmode="numeric" maxlength="9" ' +
            'autocomplete="off" placeholder="9 digits"' + (p.checking ? ' disabled' : '') + '>' +
            '<span class="actions" style="visibility:visible"><button type="button" class="go" data-act="pair_enter"' +
            (p.checking || (p.step === 'typing' && !p.code_ready) ? ' disabled' : '') + '>Pair</button></span></span>';
    if (p.wrong) {
      rows += '<span class="hint" style="color:var(--accent)">Incorrect code, type the new one.</span>';
    }
    if (p.step !== 'typing') {
      rows += '<span class="hint">The code a piccolo shows in PAIR… &gt; GENERATE PAIRING CODE.</span>';
    }
    rows += '</li>';
    if (p.step === 'typing' && (!p.code_ready || p.checking)) {
      rows += '<li>' + piccoletto_wait_lights() + '<span class="name">Waiting for ' + piccoletto_esc(who) + '</span></li>';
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
  return rows + '<li class="head">Type this code on the other device</li><li class="block"><span class="bigcode">' +
         piccoletto_esc(piccoletto_code_text(p.code)) + '</span>' +
         '<span class="hint">On the piccolo: PAIR… &gt; PAIR A DEVICE &gt; ENTER A CODE. It works across the internet.</span>' +
         '<span style="display:flex;gap:6px"><button class="btn wide" data-act="copy">Copy</button>' +
         (navigator.share ? '<button class="btn wide" data-act="share">Send…</button>' : '') + '</span></li>' +
         '<li>' + piccoletto_wait_lights() + '<span class="name">Waiting for the other device · 5 min</span></li>' +
         '<li class="block"><button class="btn" data-act="pair_cancel">Cancel</button></li>';
}

// --- the quick menu ------------------------------------------------------------------

function piccoletto_render_menu(s) {
  const qm = document.getElementById('qm');
  const open = s.menu && (s.screen === 'gamepad' || s.screen === 'remote_play');
  qm.hidden = !open;
  if (!open) {
    qm.dataset.html = '';
    return;
  }
  const tabs = [['play', 'Play']];
  if (s.screen === 'remote_play') {
    tabs.push(['picture', 'Picture']);
  }
  if (!s.guest.on && s.link.full) {
    tabs.push(['devices', 'Devices']);
  }
  if (!s.guest.on) {
    tabs.push(['host', 'Host']);
  }
  if (!tabs.some(function (t) { return t[0] === piccoletto_shell.tab; })) {
    piccoletto_shell.tab = 'play';
  }
  let html = '<div class="dim" data-act="resume"></div><div class="panel"><nav class="tabs" role="tablist">';
  for (const tab of tabs) {
    html += '<button type="button" role="tab" aria-selected="' + (tab[0] === piccoletto_shell.tab) + '" data-tab="' + tab[0] + '">' + tab[1] + '</button>';
  }
  html += '<span class="space"></span><button type="button" data-act="resume">&times;<br>Close</button></nav><div class="body">' +
          piccoletto_menu_body(s) + '</div></div>';
  if (qm.dataset.html !== html) {
    qm.dataset.html = html;
    qm.innerHTML = html;
  }
}

function piccoletto_menu_body(s) {
  const tab = piccoletto_shell.tab;
  const host = piccoletto_esc(s.link.host);
  if (tab === 'picture') {
    let html = '<h3>Picture</h3><div class="sub">Drawn here, in the browser</div><div class="items"><div class="label">Shader</div>';
    s.settings.shaders.forEach(function (label, i) {
      html += '<button type="button" class="item' + (s.settings.shader === i ? ' on' : '') + '" data-shader="' + i + '"><span class="radio"></span>' +
              '<span class="grow">' + piccoletto_esc(label) + '</span></button>';
    });
    html += '<div class="label">Pacing</div><div class="seg3">';
    PICCOLETTO_PACING.forEach(function (label, i) {
      html += '<button type="button" class="' + (s.settings.pacing === i ? 'on' : '') + '" data-pacing="' + i + '">' + label + '</button>';
    });
    return html + '</div></div>';
  }
  if (tab === 'devices') {
    return '<h3>Devices</h3><div class="sub">Who plays on ' + host + '\'s ports · tap a device, then MOVE HERE</div>' +
           '<div class="items">' + piccoletto_ports(s) + '</div>';
  }
  if (tab === 'host') {
    const kbps = s.link.kbps > 0 ? (s.link.kbps / 1000).toFixed(1) + ' Mbit/s' : '-';
    return '<h3>' + host + '</h3><div class="sub"><span class="lamp' + (s.link.state === 'ready' ? ' on' : '') + '"></span>' +
           piccoletto_esc(s.link.state) + '</div><dl class="stats"><dt>Ping</dt><dd>' + s.link.ping_ms + ' ms</dd>' +
           '<dt>Loss</dt><dd>' + (s.link.loss * 100).toFixed(1) + '%</dd>' +
           (s.screen === 'remote_play' ? '<dt>Picture</dt><dd>' + s.link.fps + ' fps · ' + kbps + '</dd><dt>Lost frames</dt><dd>' + s.link.lost + '</dd>' +
                                         '<dt>Audio gaps</dt><dd>' + s.link.audio_gaps + '</dd>' : '') +
           (s.link.delay_ms >= 0 ? '<dt>Host\'s frame delay</dt><dd>' + s.link.delay_ms + ' ms</dd>' : '') +
           '<dt>Port</dt><dd>' + (s.link.port >= 0 ? s.link.port + 1 : '-') + '</dd></dl>' +
           '<div class="items"><button type="button" class="item" data-act="measure"><span class="grow">Measure the speed again</span></button></div>';
  }
  let html = '<h3>' + host + '</h3><div class="sub"><span class="lamp' + (s.link.state === 'ready' ? ' on' : '') + '"></span>' +
             (s.screen === 'remote_play' ? 'Remote play' : 'Gamepad') + (s.link.state === 'ready' ? ' · ' + s.link.ping_ms + ' ms' : '') + '</div>' +
             '<div class="items"><button type="button" class="item primary" data-act="resume"><span class="grow">Resume<small>Back to the game (Esc)</small></span></button>';
  if (!s.guest.on) {
    if (s.screen === 'remote_play') {
      html += '<button type="button" class="item" data-act="gamepad"><span class="grow">Switch to gamepad<small>No picture here, play on its screen</small></span></button>';
    } else if (s.link.remote_play) {
      html += '<button type="button" class="item" data-act="remote"><span class="grow">Switch to remote play<small>The game\'s picture here</small></span></button>';
    }
    if (s.screen === 'remote_play' && s.link.streaming) {
      if (!s.link.headless_on) {
        html += '<button type="button" class="item" data-act="headless_on"><span class="grow">Go headless<small>' + host + '\'s window hides; only you see the game</small></span></button>';
      } else if (s.link.headless_yours) {
        html += '<button type="button" class="item" data-act="headless_off"><span class="grow">Play on ' + host + '<small>Its window comes back</small></span></button>';
      }
    }
    if (s.screen === 'remote_play') {
      html += '<button type="button" class="item" data-act="stats"><span class="grow">' + (s.settings.stream_stats ? 'Hide stats' : 'Show stats') +
              '<small>This side\'s numbers and the host\'s: which one holds the game back</small></span></button>';
    }
    if (s.link.pause_offered) {
      html += '<button type="button" class="item" data-act="pause"><span class="grow">' + (s.link.paused ? 'Resume the game' : 'Pause the game') + '</span></button>';
    }
    html += '<button type="button" class="item" data-act="settings"><span class="grow">Settings</span>›</button>';
  }
  html += '<button type="button" class="item" data-act="fullscreen"><span class="grow">Full screen</span></button>' +
          '<button type="button" class="item leave" data-act="home"><span class="grow">Leave<small>' +
          (s.guest.on ? 'Frees your seat for someone else' : 'The game keeps running on ' + host) + '</small></span></button></div>';
  return html;
}

// DEVICES: retroui's ports board, as the page draws it.
function piccoletto_ports(s) {
  if (!s.devices.known) {
    return '<div class="sub">Asking ' + piccoletto_esc(s.link.host) + '…</div>';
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
                '" data-device="' + i + '">' + piccoletto_esc(device.name) + (device.owner === 'yours' ? ' (you)' : '') + '</button>';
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
               '<small>' + piccoletto_esc(s.shader_check.name) + ' runs at ' + s.shader_check.fps.toFixed(0) + ' fps; the screen needs ' +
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
  piccoletto_shell.pane_open = true;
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

function piccoletto_close_pane() {
  piccoletto_shell.pane_open = false;
  const s = piccoletto_shell.state;
  if (s !== null && s.screen === 'pair') {
    piccoletto_go('home');
  }
  if (s !== null) {
    piccoletto_render();
  }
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
         '. Type it on the piccolo in PAIR… > PAIR A DEVICE > ENTER A CODE.';
}

function piccoletto_act(name) {
  const s = piccoletto_shell.state;
  switch (name) {
    case 'pair': piccoletto_open_pane('pair'); break;
    case 'remote': piccoletto_go('remote_play'); break;
    case 'gamepad': piccoletto_go('gamepad'); break;
    case 'home': piccoletto_go('home'); break;
    case 'menu': piccoletto_cmd(PICCOLETTO_CMD.menu, 1); break;
    case 'resume': piccoletto_cmd(PICCOLETTO_CMD.menu, 0); break;
    case 'settings': piccoletto_cmd(PICCOLETTO_CMD.menu, 0); piccoletto_open_pane('remote'); break;   // beside the game, which goes on
    case 'fullscreen': piccoletto_page_fullscreen(); break;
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
    case 'pair_done': piccoletto_cmd(PICCOLETTO_CMD.pair_done); piccoletto_shell.pane_open = false; break;
    case 'copy': piccoletto_copy(piccoletto_code_message()); break;
    case 'share': navigator.share({ text: piccoletto_code_message() }).catch(function () {}); break;
    case 'vibrate': piccoletto_cmd(PICCOLETTO_CMD.set_vibrate, s.settings.vibrate ? 0 : 1); break;
    case 'stats': piccoletto_cmd(PICCOLETTO_CMD.set_stats, s.settings.stream_stats ? 0 : 1); break;
    case 'bad_link_ok': piccoletto_cmd(PICCOLETTO_CMD.bad_link_ok); break;
    case 'name': piccoletto_send_name('name-field'); break;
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
    case 'join':
      piccoletto_send_name('join-name');
      piccoletto_cmd(PICCOLETTO_CMD.open_link, 0, 0, piccoletto_shell.join_link);
      piccoletto_shell.join_link = '';
      break;
  }
}

function piccoletto_click(event) {
  const t = event.target.closest('[data-act],[data-page],[data-tab],[data-shader],[data-pacing],[data-select],[data-play],' +
                                 '[data-pad],[data-forget],[data-pairlan],[data-device],[data-moveto]');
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
    piccoletto_go('remote_play');
  } else if (d.pad !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.select, Number(d.pad), 0, piccoletto_host_name(Number(d.pad)));
    piccoletto_go('gamepad');
  } else if (d.select !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.select, Number(d.select), 0, piccoletto_host_name(Number(d.select)));
  } else if (d.pairlan !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.pair_lan, Number(d.pairlan));
  } else if (d.page !== undefined) {
    piccoletto_open_pane(d.page);
  } else if (d.tab !== undefined) {
    const was = piccoletto_shell.tab;
    piccoletto_shell.tab = d.tab;
    if (d.tab === 'devices' && was !== 'devices') {
      piccoletto_shell.picked = -1;
      piccoletto_cmd(PICCOLETTO_CMD.devices, 1);
    } else if (d.tab !== 'devices' && was === 'devices') {
      piccoletto_cmd(PICCOLETTO_CMD.devices, 0);
    }
  } else if (d.shader !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.set_shader, Number(d.shader));
  } else if (d.pacing !== undefined) {
    piccoletto_cmd(PICCOLETTO_CMD.set_pacing, Number(d.pacing));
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

// The pad shown or hidden (multitap-pad.js): the canvas changes size.
function piccoletto_shell_pad_shown(shown) {
  void shown;
}

// Before the module: a guest link in the address (#join=...) is kept for
// JOIN and taken out of the address (the app would join at once, before a
// click; a reload or a bookmark shouldn't keep the token either).
//
// With ?ui=app the page has no JOIN card: the link stays in the address for
// the app's own start (platform_start_link reads it from there).
function piccoletto_shell_start() {
  const hash = location.hash;
  const app_ui = location.search.indexOf('ui=app') >= 0;   // (platform_page_has_controls' own test)
  if (hash.toLowerCase().indexOf('join=') >= 0 && !app_ui) {   // (any case: the app reads it lowercased)
    piccoletto_shell.join_link = hash;
    history.replaceState(null, '', location.pathname + location.search);
  }
  // A link goes straight to its screen: the first start waits for the next plain start.
  piccoletto_shell.first_start_later = hash.length > 1;
  document.addEventListener('input', function (event) {
    const target = event.target;
    const max = piccoletto_shell.state !== null ? piccoletto_shell.state.settings.name_max : 0;
    if (target !== null && (target.id === 'name-field' || target.id === 'first-name' || target.id === 'join-name')) {
      piccoletto_name_limit(target, max);
    }
  });
  document.addEventListener('change', function (event) {
    if (event.target !== null && event.target.id === 'theme-field') {
      piccoletto_cmd(PICCOLETTO_CMD.set_theme, Number(event.target.value));
    }
  });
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
        // ... and in the name's field, SAVE; in the first start card's, START (mockup: Enter is Start).
        if (type === 'keydown' && event.key === 'Enter' && target.id === 'name-field') {
          piccoletto_act('name');
        }
        if (type === 'keydown' && event.key === 'Enter' && target.id === 'first-name') {
          piccoletto_act('first_start');
          piccoletto_shell.text = '';
        }
      }
    });
  }
  document.getElementById('pair-open').addEventListener('click', function () { piccoletto_open_pane('pair'); });
  document.getElementById('settings-open').addEventListener('click', function () {
    if (piccoletto_shell.pane_open) {
      piccoletto_close_pane();
    } else {
      piccoletto_open_pane('hosts');
    }
  });
  document.getElementById('pane-hosts').addEventListener('click', function () { piccoletto_open_pane('hosts'); });
  document.getElementById('pane-pair').addEventListener('click', function () { piccoletto_open_pane('pair'); });
  document.getElementById('pane-close').addEventListener('click', piccoletto_close_pane);
  document.getElementById('menu-open').addEventListener('click', function () { piccoletto_cmd(PICCOLETTO_CMD.menu, 1); });
  document.getElementById('fullscreen').addEventListener('click', function () {
    if (document.fullscreenElement) {
      document.exitFullscreen();
    } else {
      piccoletto_page_fullscreen();
    }
  });
  setInterval(piccoletto_poll, PICCOLETTO_POLL_MS);
}
