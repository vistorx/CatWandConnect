// Serves firmware/web/ with a simulated robot, to work on the Device interface
// without hardware: `node tools/dev_server.mjs [port]` from firmware/, then
// open http://localhost:8080/. No dependencies.
//
// Update feed (docs/adr/0012): by default the page reads the real one on
// GitHub Pages. FEED=<version> (e.g. FEED=0.3.0-beta.1) serves a local feed
// offering that version on both channels, with fake OTA images, so the banner,
// the confirmation and the upload can be tried; FEED=offline makes the check
// fail. VERSION=<version> sets the simulated robot's firmware version.
//
// The .local step (homescreen.js) only shows when the page is opened by IP and
// the robot's .local name opens from the browser. Open http://127.0.0.1:<port>/
// and set LOCAL_HOST=localhost:<port> to stand in for a resolving .local name;
// without it, the robot's .local name (catwandconnect-3f9a.local with the
// default name, #195) doesn't resolve, as on some Android phones.
// LEGACY_HOST=1 simulates a robot set up before #195: plain catwandconnect.local.
// CALIBRATED=1 starts calibrated, so a Play session starts straight away.
//
// Camera (GET/PUT /api/camera): a fake camera serves a blocky picture of the
// wand that follows the simulated robot, as an MJPEG stream at
// /dev-camera/stream.mjpeg and a JPEG snapshot at /dev-camera/snapshot.jpg.
// CAMERA=stream or CAMERA=snapshot starts with it set; any other address works
// too (an unreachable one shows the page's error). The same pictures behind a
// login (Basic auth, user `cat`, password `whiskers`) are at
// /dev-camera/locked/stream.mjpeg and /dev-camera/locked/snapshot.jpg;
// CAMERA_LOGIN=1 starts with those and the login saved. The robot's Camera
// relay (GET /api/camera/stream) fetches the camera with the saved login and
// passes the image on, at most two at once. PSRAM=0 simulates a board without
// PSRAM: no relay, no login, the page loads the camera's address itself.
// RTSP: any rtsp:// address shows a short H.264 film in a loop, as the robot
// would send it; CAMERA=rtsp starts with one. In its path, "locked" asks for
// the login above, "h265", "silent" and "off" give the robot's errors. With
// RTSP_BRIDGE=<path of the program built from tools/rtsp_bridge.cpp>, rtsp://
// addresses are really relayed, with the firmware's own code; tools/rtsp_camera.py
// is a pretend camera to go with it.
//
// Camera search (/api/camera/search): finds three made-up ONVIF cameras, a
// usual one (login `cat` / `whiskers`; its snapshot is the fake camera's), one
// that only has H.265 streams (same login), and one that refuses every login.
// ONVIF=none finds nothing; asking for 192.168.1.50 by its address still
// finds the first one.
//
// The Play session journal (GET /api/journal) starts with a few made-up
// events; POST /api/time sets the simulated Robot clock, as on the robot.
//
// Stop button: POST /dev-stop-button presses it, once its pin is set in
// Settings -> Hardware -> Wiring (404 without one).
// The Schedule (GET/PUT /api/schedule) starts empty; SCHEDULE=1 starts with a
// few Time slots. Slots really start a session (with CALIBRATED=1), or journal
// why not, once a page has given the time.
//
// The simulation is rough: it moves the axes at constant speed within the
// limits and accepts settings with only basic checks. Safety behaviour is
// specified and tested in the Robot core, not here.

import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { createServer, get as httpGet } from 'node:http';
import { extname, join, normalize } from 'node:path';
import { fileURLToPath } from 'node:url';

const WEB = fileURLToPath(new URL('../web/', import.meta.url));
const PORT = Number(process.argv[2] || 8080);
let pendingReport = null;  // the Pending report, kept until sent or discarded
let restartingUntil = 0;   // a simulated restart after a firmware update
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
  '.svg': 'image/svg+xml', '.png': 'image/png', '.webmanifest': 'application/manifest+json' };

// --- Simulated robot ----------------------------------------------------------

const PAUSES = { horizontal: [0, 2], vertical: [0, 2] };  // default Pause ranges, s

const robot = {
  settings: {
    playSpeed: 0.6,
    calibrated: process.env.CALIBRATED === '1',
    axes: Object.fromEntries(['horizontal', 'vertical'].map(axis =>
      [axis, { min: 60, max: 120, stow: 90, maxSpeed: 90, minSpeed: 9, maxAccel: 360,
        pauseMin: PAUSES[axis][0], pauseMax: PAUSES[axis][1] }])),
    sessionMinutes: 10,
  },
  position: { horizontal: 90, vertical: 90 },
  command: { horizontal: 0, vertical: 0 },
  activity: 'idle',
  lastCommand: 0,
  calibration: { step: 'none', draft: null, target: null, sweep: [] },
  tuning: null,  // { target, axis, bound, speed, accel, towardMax, velocity, holdUntil } while tuning a speed or acceleration
  goto: {},      // { horizontal: degrees } while moving to a position (POST /api/position)
  play: null,    // { endsAt, axes: { horizontal: { target, speed, pauseUntil } } } during a Play session
};

let deviceName = 'CatWandConnect';
let mqtt = { enabled: false, host: '', port: 1883, user: '', passwordSet: false, connected: false, error: '',
  baseTopic: 'catwandconnect/catwandconnect-3f9a' };
let pin = '';
const CAMERA_PATHS = { stream: '/dev-camera/stream.mjpeg', snapshot: '/dev-camera/snapshot.jpg' };
const CAMERA_LOGIN = { user: 'cat', password: 'whiskers' };
const RELAY_AVAILABLE = process.env.PSRAM !== '0';
const lockedPath = path => path.replace('/dev-camera/', '/dev-camera/locked/');
let camera = { address: '', mode: 'stream', relay: true, user: '', password: '' };
if (CAMERA_PATHS[process.env.CAMERA]) {
  const login = process.env.CAMERA_LOGIN === '1';
  const path = CAMERA_PATHS[process.env.CAMERA];
  camera = { ...camera, address: `http://localhost:${PORT}${login ? lockedPath(path) : path}`, mode: process.env.CAMERA,
    ...(login ? CAMERA_LOGIN : {}) };
}
if (process.env.CAMERA === 'rtsp') {
  camera = { ...camera, address: `rtsp://localhost:8554/${process.env.CAMERA_LOGIN === '1' ? 'locked' : 'live'}`,
    ...(process.env.CAMERA_LOGIN === '1' ? CAMERA_LOGIN : {}) };
}
const isRtsp = address => /^rtsp:\/\//i.test(address);
const canRelay = address => /^(http|rtsp):\/\//i.test(address);
// lib/camera's relayed(): a board with PSRAM, an http:// or rtsp:// camera, the
// relay on (a login or RTSP always turns it on).
const cameraRelayed = () => RELAY_AVAILABLE && canRelay(camera.address)
  && (camera.relay || !!camera.user || isRtsp(camera.address));
// As GET /api/camera: never the login, only whether one is saved.
const cameraView = () => ({ address: camera.address, mode: camera.mode, relay: camera.relay,
  credentials: !!camera.user, relayAvailable: RELAY_AVAILABLE, rtspAvailable: RELAY_AVAILABLE, relayed: cameraRelayed() });
// The address's host and port as lib/camera reads them, null when it has none.
function cameraHost(address) {
  const authority = (/^(?:https?|rtsp):\/\/([^/?#]*)/i.exec(address) || ['', ''])[1].replace(/^.*@/, '');
  const [, ipv6, name, port] = /^(?:\[([^\]]*)\]|([^:]*))(.*)$/.exec(authority);
  return ipv6 || (name && name[0] !== '[') ? { host: (ipv6 || name).toLowerCase(), port } : null;
}
function sameCamera(a, b) {
  const key = address => {
    const scheme = /^[a-z]+/i.exec(address)[0].toLowerCase();
    const { host, port } = cameraHost(address);
    return [scheme, host, Number(port.slice(1)) || { http: 80, https: 443, rtsp: 554 }[scheme]].join();
  };
  return !!a && !!b && key(a) === key(b);
}
// Only complete %XX are decoded, the rest stays as typed.
const percentDecoded = text => text.replace(/%([0-9a-f]{2})/gi, (_, hex) => String.fromCharCode(parseInt(hex, 16)));
// lib/camera's rules (applyUpdate): empty, or http(s):// or rtsp:// with a host, printable
// ASCII without spaces, quotes or angle brackets, at most 200 characters; a
// login in the address moves to the login fields; an empty user name or
// password keeps the saved one, as long as the scheme, host and port stay the
// same; a login needs PSRAM and http:// or rtsp:// (a typed one is refused
// without them, a saved one is dropped); rtsp:// needs PSRAM and always relays.
function putCamera(body) {
  let address = body.address;
  if (typeof address !== 'string' || address.length > 200
    || (address && (!cameraHost(address) || /[^\x21-\x7e]|["'<>\\`]/.test(address)))) {
    return [400, { error: 'invalid_camera_address' }];
  }
  if (body.mode !== undefined && !['stream', 'snapshot'].includes(body.mode)) return [400, { error: 'invalid_camera_mode' }];
  if (body.relay !== undefined && typeof body.relay !== 'boolean') return [400, { error: 'invalid_request' }];
  const next = { address, mode: body.mode ?? 'stream', relay: body.relay ?? (camera.address ? camera.relay : true),
    user: '', password: '' };
  if (address) {
    if (body.credentials !== false && sameCamera(camera.address, address)) Object.assign(next, { user: camera.user, password: camera.password });
    if (isRtsp(address)) {
      if (!RELAY_AVAILABLE) return [400, { error: 'camera_rtsp_unsupported' }];
      Object.assign(next, { mode: 'stream', relay: true });
    }
    const inline = /^((?:https?|rtsp):\/\/)([^/?#]*)@/i.exec(address);
    if (inline) {
      const [user, ...rest] = inline[2].split(':');
      Object.assign(next, { address: inline[1] + address.slice(inline[0].length), user: percentDecoded(user),
        password: percentDecoded(rest.join(':')) });
    }
    if (body.user) next.user = body.user;
    if (body.password) next.password = body.password;
    const printable = text => /^[\x20-\x7e]*$/.test(text);
    if (typeof next.user !== 'string' || next.user.length > 64 || !printable(next.user) || next.user.includes(':')
      || (!next.user && next.password)) return [400, { error: 'invalid_camera_user' }];
    if (typeof next.password !== 'string' || next.password.length > 64 || !printable(next.password)) {
      return [400, { error: 'invalid_camera_password' }];
    }
    const typed = !!(inline || body.user || body.password);
    if (next.user && !typed && !(RELAY_AVAILABLE && canRelay(next.address))) {
      Object.assign(next, { user: '', password: '' });
    }
    if (next.user) {
      if (!RELAY_AVAILABLE) return [400, { error: 'camera_relay_unsupported' }];
      if (!canRelay(next.address)) return [400, { error: 'camera_relay_https' }];
      next.relay = true;
    }
  }
  camera = next;
  return [200, cameraView()];
}
// The robot's own RTSP client (tools/rtsp_bridge.cpp) for a camera that exists.
function bridgeRtsp(response, fail, release) {
  const bridge = spawn(process.env.RTSP_BRIDGE, [camera.address],
    { env: { ...process.env, RTSP_USER: camera.user, RTSP_PASSWORD: camera.password } });
  let heard = '';
  bridge.stderr.on('data', data => {
    process.stderr.write(data);
    heard += data;
    const type = /^type: (.*)\n/m.exec(heard);
    if (!type || response.headersSent) return;
    response.writeHead(200, { 'Content-Type': type[1], 'Cache-Control': 'no-store' });
    bridge.stdout.pipe(response);
  });
  bridge.on('error', () => {
    release();
    fail(502, 'camera_unreachable');
  });
  bridge.on('close', () => {
    release();
    if (!response.headersSent) fail(502, (/^error: (.*)$/m.exec(heard) || ['', 'camera_unreachable'])[1]);
    else response.end();
  });
  response.on('close', () => { bridge.stdout.destroy(); });  // it ends by itself then
}

// No camera: a short film in a loop, one picture at a time, its MP4 times moved on.
async function pretendRtsp(response, fail, release) {
  const path = camera.address.replace(/^rtsp:\/\/[^/]*/i, '');
  const locked = path.includes('locked') && (camera.user !== CAMERA_LOGIN.user || camera.password !== CAMERA_LOGIN.password);
  const error = locked ? 'camera_auth' : path.includes('h265') ? 'camera_h265' : path.includes('silent') ? 'camera_silent'
    : path.includes('off') ? 'camera_unreachable' : '';
  if (error) {
    release();
    return fail(502, error);
  }
  const film = await readFile(new URL('samples/rtsp-camera.mp4', import.meta.url));
  const boxes = [];
  for (let at = 0; at < film.length; at += film.readUInt32BE(at)) boxes.push(film.subarray(at, at + film.readUInt32BE(at)));
  const codec = film.subarray(film.indexOf('avcC') + 5, film.indexOf('avcC') + 8).toString('hex');
  response.writeHead(200, { 'Content-Type': `video/mp4; codecs="avc1.${codec}"`, 'Cache-Control': 'no-store' });
  response.write(Buffer.concat(boxes.slice(0, 2)));
  const pictures = (boxes.length - 2) / 2;
  let sent = 0;
  let time = 0n;
  const start = Date.now();
  const timer = setInterval(() => {
    if (sent > (Date.now() - start) * 15 / 1000) return;
    const at = 2 + 2 * (sent++ % pictures);
    const [head, data] = [Buffer.from(boxes[at]), boxes[at + 1]];
    head.writeUInt32BE(sent, head.indexOf('mfhd') + 8);
    head.writeBigUInt64BE(time, head.indexOf('tfdt') + 8);
    time += BigInt(head.readUInt32BE(head.indexOf('trun') + 16));
    response.write(head);
    response.write(data);
  }, 20);
  response.on('close', () => {
    clearInterval(timer);
    release();
  });
}

// The Camera search: made-up ONVIF cameras, answering like lib/onvif.
const onvifStream = (name, codec, width, height, fps, path, snapshot, more = {}) => ({ name, codec, width, height, fps,
  address: path ? `rtsp://192.168.1.50/${path}` : '', snapshot, snapshotLogin: true, loginInside: false,
  playable: ['h264', 'jpeg'].includes(codec), recommended: false, ...more });
const ONVIF_CAMERAS = [
  { address: '192.168.1.50', name: 'Living room', hardware: 'Simulated 1', login: true, streams: [
    onvifStream('mainStream', 'h264', 2560, 1440, 20, 'main', `http://localhost:${PORT}${lockedPath(CAMERA_PATHS.snapshot)}`),
    onvifStream('subStream', 'h264', 640, 360, 15, 'sub', `http://localhost:${PORT}${CAMERA_PATHS.snapshot}`, { snapshotLogin: false, recommended: true })] },
  { address: '192.168.1.51:2020', name: 'Garden <b>with a long name that wraps on a phone</b>', hardware: 'Simulated 2', login: true, streams: [
    onvifStream('main', 'h265', 3840, 2160, 25, '', ''), onvifStream('sub', 'h265', 1280, 720, 15, '', '')] },
  { address: '192.168.1.52:8000', name: '', hardware: 'Simulated 3', login: false, streams: [] },
];
let cameraSearch = { state: 'idle', error: null, cameras: [], camera: null };
function runCameraSearch(state, ms, finish) {
  if (['searching', 'reading'].includes(cameraSearch.state)) return [409, { error: 'camera_search_busy' }];
  cameraSearch = { state, error: null, cameras: state === 'searching' ? [] : cameraSearch.cameras, camera: null };
  setTimeout(() => { cameraSearch = { ...cameraSearch, state: 'done', ...finish() }; }, ms);
  return [202, cameraSearch];
}
const onvifList = cameras => cameras.map(({ address, name, hardware }) => ({ address, name, hardware }));
function searchCameras(body) {
  if (body.address === undefined) {
    return runCameraSearch('searching', 2000, () => ({ cameras: process.env.ONVIF === 'none' ? [] : onvifList(ONVIF_CAMERAS) }));
  }
  const [, host] = /^((?:\d{1,3}\.){3}\d{1,3})(?::\d{1,5})?$/.exec(body.address) || [];
  if (!host) return [400, { error: 'invalid_search_address' }];
  if (!host.startsWith('192.168.1.')) return [400, { error: 'not_home_network' }];
  return runCameraSearch('searching', 1500, () => ({ cameras: onvifList(ONVIF_CAMERAS.filter(c => c.address.split(':')[0] === host)) }));
}
function readOnvifCamera(body) {
  if (!cameraSearch.cameras.some(c => c.address === body.address)) return [404, { error: 'camera_not_found' }];
  const { login, streams } = ONVIF_CAMERAS.find(c => c.address === body.address);
  const ok = login && body.user === CAMERA_LOGIN.user && body.password === CAMERA_LOGIN.password;
  return runCameraSearch('reading', 1200, () => (ok ? { camera: { address: body.address, streams } } : { state: 'error', error: 'camera_auth' }));
}
// The Camera relay: the camera's answer passed on as is, at most two at once.
let relayViewers = 0;
function relayCamera(request, response) {
  const fail = (code, error) => send(response, code, { error });
  if (!cameraRelayed()) return fail(404, 'camera_not_relayed');
  if (relayViewers >= 2) return fail(503, 'camera_busy');
  relayViewers++;
  let released = false;
  const release = () => { if (!released) { released = true; relayViewers--; } };
  if (isRtsp(camera.address)) return (process.env.RTSP_BRIDGE ? bridgeRtsp : pretendRtsp)(response, fail, release);
  const headers = { 'User-Agent': 'CatWandConnect' };
  if (camera.user) headers.Authorization = `Basic ${Buffer.from(`${camera.user}:${camera.password}`).toString('base64')}`;
  let target;
  try {
    target = new URL(camera.address);
  } catch {  // a port that isn't one, for example
    release();
    return fail(404, 'camera_not_relayed');
  }
  const upstream = httpGet(target, { headers, timeout: 3000 }, answer => {
    upstream.setTimeout(10000);  // the robot ends a stalled image after 10 s
    const type = answer.headers['content-type'] || '';
    const error = answer.statusCode === 401 || answer.statusCode === 403 ? 'camera_auth'
      : answer.statusCode < 200 || answer.statusCode > 299 || !/^(image|multipart)\//i.test(type) ? 'camera_bad_response' : '';
    if (error) {
      answer.resume();
      release();
      return fail(502, error);
    }
    response.writeHead(200, { 'Content-Type': type, 'Cache-Control': 'no-store' });
    answer.pipe(response);
    answer.on('end', release);
  });
  upstream.on('timeout', () => upstream.destroy(new Error('timeout')));
  upstream.on('error', () => {
    release();
    if (!response.headersSent) fail(502, 'camera_unreachable');
    else response.destroy();
  });
  // The phone went away: close the camera connection at once.
  response.on('close', () => { upstream.destroy(); release(); });
}
// Remote access (GET/PUT /api/remote-access): a valid key connects through the
// relay after 3 s. A key containing "expired" ends in key_expired instead,
// "error" in error, "direct" in connected_direct (Tailscale only: NetBird is
// always through its relay), and "slow" stays connecting, so the setup wizard
// (remote.html) can show every state; NetBird setup keys are UUIDs, so there
// the words go in hexadecimal: a key starting with "E" expires, with "0"
// errs, with "5" stays slow.
// With the owner's own Headscale server (managementUrl), keys are hskey-auth-…
// and a server name containing "down" stays connecting with the problem
// server_unreachable.
// With WireGuard the key is a client configuration, checked like on the robot,
// and the server's name (Endpoint) decides: "down" ends in error with
// no_handshake, "unknown" stays connecting with server_not_found; a tunnel
// address in 192.168.1.0/24 (the simulated home) gives overlaps_home, and
// AllowedIPs with 192.168.0.0/16 connects with ranges_left_out.
// REMOTE=<state> starts in that state (off, connecting, connected_direct,
// connected_relay, connected, key_expired, error, unsupported,
// restart_required); REMOTE_PROVIDER=netbird or wireguard starts with it chosen; REMOTE_VIA=1 treats
// every request as coming over remote access, so a firmware update asks for
// its second confirmation and the wizard offers the home-screen tip.
// REMOTE_EXPIRY_DAYS=<n> makes the robot's key expire in n days (default 180,
// negative = already past, `never` = no expiry), for the main screen's banner.
// Like the robot, NetBird's client starts once per boot: once it ran, a new
// start shows restart_required for 3 s (the simulated restart), then connects.
const REMOTE_ADDRESS = { tailscale: '100.101.102.103', netbird: '100.92.4.7', wireguard: '10.8.0.5' };
const NETBIRD_CLOUD = 'https://api.netbird.io';
const EXPIRY_DAYS = process.env.REMOTE_EXPIRY_DAYS ?? '180';
const remoteExpiry = EXPIRY_DAYS === 'never' ? null : Math.floor(Date.now() / 1000 + Number(EXPIRY_DAYS) * 86400);
const remoteProvider = ['netbird', 'wireguard'].includes(process.env.REMOTE_PROVIDER) ? process.env.REMOTE_PROVIDER : 'tailscale';
let remote = { enabled: false, state: 'off', key: '', since: 0, provider: remoteProvider,
  server: remoteProvider === 'netbird' ? NETBIRD_CLOUD : '' };
if (process.env.REMOTE) {
  remote = { ...remote, enabled: process.env.REMOTE !== 'off' && process.env.REMOTE !== 'unsupported',
    state: process.env.REMOTE, key: remoteProvider === 'netbird' ? 'A616097E-FCF0-48FA-9354-CA4A61142761' : 'tskey-auth-simulated',
    since: process.env.REMOTE === 'restart_required' ? Date.now() : 0 };
}
let netbirdRan = remote.enabled && remote.provider === 'netbird';  // in this simulated boot
const viaRemote = () => process.env.REMOTE_VIA === '1';
const REMOTE_OUTCOMES = {
  tailscale: [['expired', 'key_expired'], ['error', 'error'], ['direct', 'connected_direct'], ['slow', 'connecting']],
  netbird: [[/^E/i, 'key_expired'], [/^0/, 'error'], [/^5/, 'connecting']],
  wireguard: [[/^address\s*=\s*192\.168\.1\./im, 'error'], [/^endpoint\s*=.*down/im, 'error'], [/^endpoint\s*=.*unknown/im, 'connecting'], [/^/, 'connected']],
};
const REMOTE_KEYS = { tailscale: /^tskey-[A-Za-z0-9-]{1,114}$/, netbird: /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i, wireguard: null };
// What is wrong with a WireGuard configuration, null when nothing is
// (lib/remote_access/wireguard.cpp, simplified).
function wireguardError(text) {
  if (text.length > 4096) return 'wg_too_long';
  const lines = text.split(/\r?\n/).map(l => l.replace(/[#;].*/, '').trim()).filter(Boolean);
  if (!lines.length) return 'wg_empty';
  const key = v => /^[A-Za-z0-9+/]{42}[AEIMQUYcgkosw048]=$/.test(v || '');
  const range = v => /^(\d{1,3}\.){3}\d{1,3}(\/\d{1,2})?$/.test(v) && v.split(/[./]/).every((n, i) => Number(n) <= (i < 4 ? 255 : 32));
  const c = { interface: {}, peer: {} };
  let section = null, peers = 0;
  for (const line of lines) {
    if (line[0] === '[') {
      section = { '[interface]': 'interface', '[peer]': 'peer' }[line.toLowerCase()];
      if (!section) return 'wg_syntax';
      if (section === 'peer' && ++peers > 1) return 'wg_several_peers';
      continue;
    }
    const [, name, value] = line.match(/^([^=]+?)\s*=\s*(.*)$/) || [];
    if (!name || !section) return 'wg_syntax';
    const k = name.toLowerCase();
    c[section][k] = c[section][k] && ['address', 'allowedips'].includes(k) ? `${c[section][k]},${value}` : value;
  }
  const v4 = list => (list || '').split(',').map(s => s.trim()).filter(s => s && !s.includes(':'));
  const { interface: i, peer: p } = c;
  if (!key(i.privatekey)) return 'wg_private_key';
  const addresses = v4(i.address);
  if (!addresses.length) return 'wg_no_address';
  if (!addresses.every(range)) return 'wg_address';
  if (addresses.length > 1) return 'wg_several_addresses';
  for (const [value, min, max] of [[i.listenport, 0, 65535], [i.mtu, 576, 1420], [p.persistentkeepalive === 'off' ? 0 : p.persistentkeepalive, 0, 65535]]) {
    if (value !== undefined && !(/^\d+$/.test(value) && value >= min && value <= max)) return 'wg_number';
  }
  if (!peers) return 'wg_no_peer';
  if (!key(p.publickey)) return 'wg_public_key';
  if (p.presharedkey !== undefined && !key(p.presharedkey)) return 'wg_preshared_key';
  if (!p.endpoint) return 'wg_no_endpoint';
  if (/^\[|^[^/]*:[^/]*:/.test(p.endpoint)) return 'wg_endpoint_ipv6';
  const [, port] = p.endpoint.match(/^[A-Za-z0-9._-]{1,100}:(\d{1,5})$/) || [];
  if (!port || port < 1 || port > 65535) return 'wg_endpoint';
  const allowed = v4(p.allowedips);
  if (!allowed.length) return 'wg_no_allowed_ips';
  if (!allowed.every(range)) return 'wg_allowed_ips';
  if (allowed.length > 8) return 'wg_too_many_ranges';
  const wide = r => Number(r.split('/')[1] ?? 32) < 8;
  if (Number(addresses[0].split('/')[1] ?? 32) === 32 && allowed.every(wide)) return 'wg_allowed_everything';
  return null;
}
const HEADSCALE_KEY = /^(?!tskey-)(?!hskey-(?!auth-))[A-Za-z0-9_-]{16,120}$/;
const REMOTE_SERVER = /^https:\/\/[A-Za-z0-9.-]+(:\d{1,5})?\/?$/;
const remoteAvailable = () => remote.state !== 'unsupported';
function remoteView() {
  if (remote.state === 'restart_required' && Date.now() - remote.since > 3000) {
    remote.state = 'connecting';  // the simulated robot restarted
    remote.since = Date.now();
    netbirdRan = remote.provider === 'netbird';
  }
  const down = remote.provider === 'tailscale' && /down/.test(remote.server) && remote.state === 'connecting';
  if (!down && remote.state === 'connecting' && remote.since && Date.now() - remote.since > 3000) {
    const outcome = REMOTE_OUTCOMES[remote.provider].find(([word]) => (word instanceof RegExp ? word.test(remote.key) : remote.key.includes(word)));
    remote.state = (outcome || [])[1] || 'connected_relay';
  }
  const connected = remote.state.startsWith('connected');
  return { enabled: remote.enabled, state: remote.state, provider: remote.provider, managementUrl: remote.server,
    providers: ['tailscale', 'netbird', 'wireguard'].map(id => ({ id, available: remoteAvailable(), routes: id === 'tailscale' })),
    address: connected ? REMOTE_ADDRESS[remote.provider] : '', deviceName: info().hostname.replace(/\.local$/, ''),
    keyExpiry: connected && remote.provider === 'tailscale' ? remoteExpiry : null, routes: remote.provider === 'tailscale',
    problem: down && Date.now() - remote.since > 3000 ? 'server_unreachable' : wireguardProblem(),
    viaRemoteAccess: viaRemote() };
}
function wireguardProblem() {
  if (remote.provider !== 'wireguard') return null;
  if (remote.state === 'error') return /^address\s*=\s*192\.168\.1\./im.test(remote.key) ? 'overlaps_home' : 'no_handshake';
  if (remote.state === 'connecting' && /^endpoint\s*=.*unknown/im.test(remote.key)) return 'server_not_found';
  return remote.state === 'connected' && remote.key.includes('192.168.0.0/16') ? 'ranges_left_out' : null;
}
// What is wrong with an own server's address, like the robot (lib/remote_access).
function serverError(provider, server) {
  if (provider === 'netbird') return server.length > 127 || !REMOTE_SERVER.test(server) ? 'invalid_url' : null;
  if (!server) return null;
  if (!server.startsWith('https://')) return 'url_not_https';
  if (/^https:\/\/[^/]*\/./.test(server)) return 'url_path';
  if (server.slice(8).split(/[:/]/)[0].length > 63 || server.length > 127) return 'url_too_long';
  return REMOTE_SERVER.test(server) ? null : 'invalid_url';
}
function putRemote(body) {
  if (typeof body.enabled !== 'boolean') return [400, { error: 'invalid_request' }];
  const key = typeof body.key === 'string' ? body.key : '';
  const provider = body.provider ?? remote.provider;
  if (!(provider in REMOTE_KEYS)) return [400, { error: 'invalid_provider' }];
  let server = typeof body.managementUrl === 'string' ? body.managementUrl : provider === remote.provider ? remote.server : '';
  if (provider === 'netbird') server ||= NETBIRD_CLOUD;
  if (provider === 'wireguard') server = '';  // in its configuration
  const sameDevice = remote.enabled && provider === remote.provider && server === remote.server;
  if (body.enabled && !remoteAvailable()) return [400, { error: 'unsupported' }];
  const wrong = serverError(provider, server);
  if (body.enabled && wrong) return [400, { error: wrong }];
  if (body.enabled && !key && !sameDevice) return [400, { error: 'key_required' }];
  if (body.enabled && key && provider === 'wireguard') {
    const error = wireguardError(key);
    if (error) return [400, { error }];
  } else if (body.enabled && key && !(provider === 'tailscale' && server ? HEADSCALE_KEY : REMOTE_KEYS[provider]).test(key)) return [400, { error: 'invalid_key' }];
  if (!body.enabled) remote = { ...remote, enabled: false, state: 'off', key: '', since: 0 };
  else if (key) {
    remote = { enabled: true, state: netbirdRan ? 'restart_required' : 'connecting', key, since: Date.now(), provider, server };
    if (provider === 'netbird') netbirdRan = true;
  }
  return [200, remoteView()];
}
let wrongPins = 0;
let lockedUntil = 0;  // simulated lockout: 30 s after 5 wrong PINs
let scanToggle = false;
// The simulated Wi-Fi: a change from the home network to any password but
// "wrong" succeeds after 3 s; "wrong" fails, then rejoins the previous one.
// The .local name /api/wifi/status reports: the simulated robot's own, unless overridden.
const localHost = () => process.env.LOCAL_HOST || info().hostname;
const wifi = { ssid: 'Simulated', target: '', failedSsid: '', mode: 'connected', until: 0 };

function wifiStatus() {
  const hotspot = process.env.HOTSPOT === '1';
  if (hotspot) return { mode: 'hotspot', failed: false, ssid: '', ip: '', host: localHost(), hotspot: true, failedSsid: '' };
  if (wifi.mode !== 'connected' && Date.now() >= wifi.until) {
    if (wifi.mode === 'trying' && wifi.wrong) {
      wifi.failedSsid = wifi.target;
      wifi.mode = 'rejoining';
      wifi.until = Date.now() + 3000;
    } else {
      if (wifi.mode === 'trying') wifi.ssid = wifi.target;
      wifi.mode = 'connected';
    }
  }
  const connected = wifi.mode === 'connected';
  return { mode: connected ? 'connected' : 'connecting', failed: !!wifi.failedSsid,
    ssid: connected ? wifi.ssid : wifi.mode === 'trying' ? wifi.target : wifi.ssid,
    ip: connected ? '127.0.0.1' : '', host: localHost(), hotspot: false, failedSsid: wifi.failedSsid };
}

function changeWifi(form) {
  const ssid = form.get('ssid');
  if (!ssid) return [400, 'Missing network name'];
  Object.assign(wifi, { target: ssid, wrong: form.get('password') === 'wrong', failedSsid: '', mode: 'trying', until: Date.now() + 3000 });
  return [202, {}];
}
const tokens = new Set();

// Mirrors the robot's settings PIN: protected routes need a session token.
function authorized(request) {
  if (!pin) return true;
  const header = request.headers.authorization || '';
  return tokens.has(header.replace(/^Bearer /, ''));
}

const PROTECTED = new Set(['POST /api/calibration', 'POST /api/speed-tuning', 'PUT /api/hardware', 'PUT /api/device', 'PUT /api/auth/pin',
  'POST /api/wifi', 'PUT /api/mqtt', 'PUT /api/remote-access', 'PUT /api/camera', 'POST /api/camera/search', 'POST /api/camera/search/read', 'GET /api/camera/search', 'PUT /api/schedule']);
let startedAt = Date.now();
let firmwareVersion = process.env.VERSION || '0.0.0-dev (simulator)';
let channel = null;  // the Update channel; null = never set, follows the firmware
let available = { version: '', notes: '' };  // POST /api/update/available
const channelNow = () => channel || (firmwareVersion.includes('-beta') ? 'beta' : 'stable');
const FEED = process.env.FEED || '';
const FEED_PATH = '/dev-feed/channels.json';
function feed() {
  const entry = name => ({ version: FEED, tag: `v${FEED}`,
    notes: `https://github.com/vistorx/CatWandConnect/releases/tag/v${FEED}`,
    summary: 'Simulated release: one-tap updates from the robot\'s page.',
    ota: Object.fromEntries([['ESP32', 'esp32'], ['ESP32-S3', 'esp32s3'], ['ESP32-C3', 'esp32c3']]
      .map(([family, env]) => [family, `${name}/catwandconnect-${env}-ota.bin`])) });
  return { stable: entry('stable'), beta: entry('beta') };
}
// docs/api.md: the API version and the Device ID, as GET /api/info and the
// _catwandconnect._tcp TXT records give them.
const API_VERSION = 1;
const DEVICE_ID = '3f9a12c4';

// lib/identity's rule (#195): a name giving "catwandconnect" gets the first 4
// digits of the Device ID, except on a robot set up before that (LEGACY_HOST=1).
function hostnameFor(name) {
  const host = name.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase()
    .replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '') || 'catwandconnect';
  if (host !== 'catwandconnect' || process.env.LEGACY_HOST === '1') return host;
  return `${host}-${DEVICE_ID.slice(0, 4)}`;
}

function info() {
  return { name: deviceName, hostname: `${hostnameFor(deviceName)}.local`,
    defaultHostname: `${hostnameFor('CatWandConnect')}.local`, version: firmwareVersion, api: API_VERSION, id: DEVICE_ID,
    channel: channelNow(), chipFamily: 'ESP32', chip: 'ESP32-D0WD-V3',
    chipRevision: 3, cores: 2, cpuMhz: 240, flashMb: 4, freeHeap: 182000, mac: '24:6F:28:00:00:01',
    ssid: 'Simulated', ip: '127.0.0.1', rssi: -61, uptime: Math.floor((Date.now() - startedAt) / 1000), temperature: 47.5 };
}

let hardware = {
  chip: 'ESP32',
  allowedPins: [4, 13, 14, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33],
  stopButtonPin: null,
  axes: { horizontal: { pin: 18, inverted: false, minPulse: 400, maxPulse: 2200 },
    vertical: { pin: 19, inverted: false, minPulse: 600, maxPulse: 2400 } },
};

function putHardware(body) {
  const next = structuredClone(hardware);
  for (const axis of ['horizontal', 'vertical']) Object.assign(next.axes[axis], body.axes?.[axis] ?? {});
  for (const axis of ['horizontal', 'vertical']) {
    const a = next.axes[axis];
    if (!next.allowedPins.includes(a.pin)) return [400, { error: 'pin_not_allowed', axis }];
    if (a.minPulse < 300 || a.maxPulse > 2700 || a.minPulse + 500 > a.maxPulse) return [400, { error: 'pulse_out_of_range', axis }];
  }
  if (next.axes.horizontal.pin === next.axes.vertical.pin) return [400, { error: 'pin_duplicate', axis: 'vertical' }];
  if ('stopButtonPin' in body) next.stopButtonPin = body.stopButtonPin;  // left out: unchanged; null: none
  if (next.stopButtonPin !== null) {
    if (!next.allowedPins.includes(next.stopButtonPin)) return [400, { error: 'stop_button_pin_not_allowed' }];
    if ([next.axes.horizontal.pin, next.axes.vertical.pin].includes(next.stopButtonPin)) {
      return [400, { error: 'stop_button_pin_duplicate' }];
    }
  }
  const reset = ['horizontal', 'vertical'].some(axis => ['inverted', 'minPulse', 'maxPulse']
    .some(key => next.axes[axis][key] !== hardware.axes[axis][key]));
  if (reset) robot.settings.calibrated = false;
  hardware = next;
  return [200, { ...hardware, restart: true, calibrationReset: reset }];
}

const STEP_ORDER = ['horizontal_min', 'horizontal_max', 'vertical_min', 'vertical_max', 'stow', 'sweep', 'confirm'];

function calibrationView() {
  const c = robot.calibration;
  const draft = c.draft ?? Object.fromEntries(['horizontal', 'vertical'].map(axis => {
    const { min, max, stow } = robot.settings.axes[axis];
    return [axis, { min, max, stow }];
  }));
  return { step: c.step, draft };
}

// Like the Robot core: each step moves its axis to the value it is about to set.
function enterStep(step) {
  const c = robot.calibration;
  c.step = step;
  const [axis, end] = step.split('_');
  if (end === 'min' || end === 'max') c.target[axis] = c.draft[axis][end];
  if (step === 'stow') for (const a of ['horizontal', 'vertical']) c.target[a] = c.draft[a].stow;
}

function calibrate(body) {
  const c = robot.calibration;
  const pos = robot.position;
  if (body.action === 'start') {
    c.draft = calibrationView().draft;
    c.target = { ...pos };
    enterStep('horizontal_min');
    leavePlay('calibration');
    robot.activity = 'calibrating';
  } else if (body.action === 'nudge' && c.step !== 'none') {
    c.target[body.axis] = Math.max(0, Math.min(180, c.target[body.axis] + Number(body.degrees)));
  } else if (body.action === 'mark') {
    const [axis, end] = c.step.split('_');
    if (end === 'max' && pos[axis] <= c.draft[axis].min) return [400, { error: 'travel_order', axis }];
    if (end) c.draft[axis][end] = round(pos[axis]);
    if (c.step === 'stow') {
      for (const a of ['horizontal', 'vertical']) {
        if (pos[a] < c.draft[a].min || pos[a] > c.draft[a].max) return [400, { error: 'stow_out_of_travel', axis: a }];
        c.draft[a].stow = round(pos[a]);
      }
      const d = c.draft;
      c.sweep = [[d.horizontal.min, d.vertical.min], [d.horizontal.max, d.vertical.min], [d.horizontal.max, d.vertical.max],
        [d.horizontal.min, d.vertical.max], [d.horizontal.min, d.vertical.min], [d.horizontal.stow, d.vertical.stow]];
    }
    enterStep(STEP_ORDER[STEP_ORDER.indexOf(c.step) + 1]);
  } else if (body.action === 'confirm' && c.step === 'confirm') {
    for (const a of ['horizontal', 'vertical']) Object.assign(robot.settings.axes[a], c.draft[a]);
    robot.settings.calibrated = true;
    c.step = 'none';
    stow();
  } else if (body.action === 'cancel') {
    c.step = 'none';
    stow();
  } else if (body.action === 'reverse') {
    // Like the Robot core: mirror every angle of the axis so the wand stays put,
    // flip the wiring, and start the axis over at its minimum.
    const axis = body.axis;
    if (!['horizontal', 'vertical'].includes(axis) || !c.step.startsWith(axis + '_')) return [400, { error: 'invalid_request' }];
    const mirror = a => round(180 - a);
    for (const values of [c.draft[axis], robot.settings.axes[axis]]) {
      const { min, max, stow } = values;
      Object.assign(values, { min: mirror(max), max: mirror(min), stow: mirror(stow) });
    }
    robot.position[axis] = mirror(robot.position[axis]);
    c.target[axis] = robot.position[axis];
    hardware.axes[axis].inverted = !hardware.axes[axis].inverted;
    enterStep(axis + '_min');
  }
  return [200, calibrationView()];
}

// --- Speed tuning (lib/robot_core Robot::startSpeedTuning and friends) ------------

function tuningView() {
  const t = robot.tuning;
  if (robot.activity !== 'tuning_speed' || !t) return { active: false };
  return { active: true, target: t.target, axis: t.axis, bound: t.bound, speed: t.speed,
    ...(t.target === 'accel' ? { accel: t.accel } : {}) };
}

function accelStep(accel, faster) {
  if (faster ? accel < 200 : accel <= 200) return 20;
  if (faster ? accel < 500 : accel <= 500) return 50;
  return 100;
}

function tuningStep(speed, faster) {
  if (faster ? speed < 30 : speed <= 30) return 2;
  if (faster ? speed < 90 : speed <= 90) return 5;
  return 10;
}

function speedTuning(body) {
  const t = robot.tuning;
  const tuning = robot.activity === 'tuning_speed';
  if (body.action === 'start') {
    const target = body.target ?? 'speed';
    const accel = target === 'accel';
    if (!['speed', 'accel'].includes(target) || !['horizontal', 'vertical'].includes(body.axis)
        || (!accel && !['min', 'max'].includes(body.bound))
        || !robot.settings.calibrated || robot.activity === 'stowing' || robot.activity === 'calibrating') {
      return [400, { error: 'invalid_request' }];
    }
    const a = robot.settings.axes[body.axis];
    const bound = accel ? 'max' : body.bound;
    robot.command = { horizontal: 0, vertical: 0 };
    robot.tuning = { target, axis: body.axis, bound, speed: bound === 'max' ? a.maxSpeed : a.minSpeed,
      accel: a.maxAccel, towardMax: true, velocity: 0, holdUntil: 0 };
    leavePlay('speed_tuning');
    robot.activity = 'tuning_speed';
  } else if (body.action === 'faster' || body.action === 'slower') {
    if (tuning && t.target === 'accel') {
      const faster = body.action === 'faster';
      t.accel = Math.max(20, Math.min(2000, t.accel + (faster ? 1 : -1) * accelStep(t.accel, faster)));
    } else if (tuning) {
      const faster = body.action === 'faster';
      const lowest = t.bound === 'max' ? 10 : 1;
      const next = t.speed + (faster ? 1 : -1) * tuningStep(t.speed, faster);
      t.speed = Math.max(lowest, Math.min(360, next));
    }
  } else if (body.action === 'keep') {
    if (tuning) {
      const a = { ...robot.settings.axes[t.axis] };
      if (t.target === 'accel') {
        a.maxAccel = t.accel;
      } else if (t.bound === 'max') {
        a.maxSpeed = t.speed;
        if (a.minSpeed >= a.maxSpeed) a.minSpeed = Math.max(1, a.maxSpeed / 10);
      } else {
        if (t.speed >= a.maxSpeed) return [400, { error: 'min_speed_out_of_range', axis: t.axis }];
        a.minSpeed = t.speed;
      }
      robot.settings.axes[t.axis] = a;
      stow();
    }
  } else if (body.action === 'cancel') {
    if (tuning) stow();
  } else {
    return [400, { error: 'invalid_request' }];
  }
  return [200, tuningView()];
}

// --- Play session journal and Robot clock (lib/play_journal) -------------------

// RAM only, like the robot's: unset until a page load sends the browser's time.
let robotClock = null;  // { epochMs, at (Date.now() when set), offset, zone }
const clockNowS = () => Math.floor((robotClock.epochMs + Date.now() - robotClock.at) / 1000);
const bootS = () => Math.floor((Date.now() - startedAt) / 1000);
// Seeded so the Info page shows each kind of line: one from before a restart
// (time unknown), one dated, and one undated from this boot.
const journal = [
  { id: 1, what: 'started', source: 'device_interface', reason: null, at: null, uptime: null },
  { id: 2, what: 'ended', source: 'device_interface', reason: null, at: Math.floor(Date.now() / 1000) - 26 * 3600, uptime: null },
  { id: 3, what: 'refused', source: 'home_assistant_mqtt', reason: 'not_calibrated', at: null, uptime: 0 },
];
let journalId = 3;
// Who the simulator thinks sends a command (the robot reads a header or the /ws hello).
let commandSource = 'device_interface';

function journalEvent(e) {
  const age = e.uptime !== null ? bootS() - e.uptime : (e.at && robotClock ? clockNowS() - e.at : null);
  return { id: e.id, what: e.what, source: e.source, reason: e.reason, at: e.at, ago: age };
}

function sessionsToday() {
  if (!robotClock) return null;
  const day = s => Math.floor((s + offsetAt(s) * 60) / 86400);
  const today = day(clockNowS());
  return journal.filter(e => e.what === 'started' && e.at && day(e.at) === today).length;
}

function record(what, reason = null, source = commandSource) {
  const e = { id: ++journalId, what, source, reason, at: robotClock ? clockNowS() : null, uptime: bootS() };
  journal.push(e);
  if (journal.length > 50) journal.shift();
  console.log(`[play] Play session ${what}${reason ? `: ${reason}` : ''}, from ${source}`);
  broadcast({ t: 'journal', event: journalEvent(e) });
}

function journalView() {
  return [200, { clock: { set: !!robotClock, offset: robotClock ? offsetAt(clockNowS()) : null, zone: robotClock?.zone ?? null },
    sessionsToday: sessionsToday(), events: journal.slice().reverse().map(journalEvent) }];
}

function setTime(body) {
  const { epochMs, offset, zone = '', offsets } = body;
  if (typeof epochMs !== 'number' || !Number.isInteger(offset)) return [400, { error: 'invalid_request' }];
  if (epochMs < 1704067200000 || epochMs >= 4102444800000 || offset < -720 || offset > 840
    || typeof zone !== 'string' || zone.length > 64 || !/^[A-Za-z0-9/_+-]*$/.test(zone)
    || (offsets !== undefined && !validOffsets(offsets))) return [400, { error: 'invalid_time' }];
  robotClock = { epochMs, at: Date.now(), offsets: offsets ?? [[0, offset]], zone };
  // The robot's own zone, saved with the Schedule, wins over a visitor's.
  if (schedule.zone && (schedule.zone !== zone || !offsets)) Object.assign(robotClock, { zone: schedule.zone, offsets: schedule.offsets });
  const now = clockNowS();
  for (const e of journal) if (e.uptime !== null && !e.at) e.at = now - (bootS() - e.uptime);
  return [200, { set: true, sessionsToday: sessionsToday() }];
}

// --- Schedule (lib/schedule) ----------------------------------------------------

const validOffsets = list => Array.isArray(list) && list.length >= 1 && list.length <= 12
  && list.every((pair, i) => Array.isArray(pair) && pair.length === 2 && pair.every(Number.isInteger)
    && pair[1] >= -720 && pair[1] <= 840 && (i === 0 || pair[0] > list[i - 1][0]));
const offsetAt = s => robotClock.offsets.reduce((found, [from, offset]) => (from <= s ? offset : found), robotClock.offsets[0][1]);
const minutesOf = text => (/^([01][0-9]|2[0-3]):[0-5][0-9]$/.test(text) ? Number(text.slice(0, 2)) * 60 + Number(text.slice(3)) : -1);

let schedule = { enabled: true, automatic: true, slots: [], restMinutes: 30, dailyLimit: 8,
  quietHours: { enabled: false, from: '22:00', to: '07:00' }, zone: '', offsets: [] };
if (process.env.SCHEDULE === '1') {
  schedule.slots = [{ start: '18:00', days: 127, minutes: 15 }, { start: '10:00', days: 96, minutes: null }];
}
let scheduleLastS = -1;  // the clock at the last tick
const scheduleDone = new Set();

function isQuiet(minute) {
  if (!schedule.quietHours.enabled) return false;
  const from = minutesOf(schedule.quietHours.from);
  const to = minutesOf(schedule.quietHours.to);
  return from < to ? minute >= from && minute < to : minute >= from || minute < to;
}

// When the local clock first shows `minute` on that local day; undefined in the skipped hour.
const startOf = (day, minute) => robotClock.offsets.map(([, offset]) => ({ offset, s: day * 86400 + (minute - offset) * 60 }))
  .filter(({ offset, s }) => offsetAt(s) === offset).map(({ s }) => s).sort((a, b) => a - b)[0];

// Every start of the slots, over `days` local days from today: [start, slot].
function starts(days) {
  const now = clockNowS();
  const today = Math.floor((now + offsetAt(now) * 60) / 86400);
  const list = [];
  for (let day = today; day <= today + days; day++) {
    for (const slot of schedule.slots) {
      if (!(slot.days & (1 << ((day + 3) % 7)))) continue;
      const start = startOf(day, minutesOf(slot.start));
      if (start !== undefined && !scheduleDone.has(start)) list.push([start, slot]);
    }
  }
  return list.sort((a, b) => a[0] - b[0]);
}

function nextStart() {
  if (!robotClock || !schedule.enabled || !schedule.automatic) return null;
  const now = clockNowS();
  return starts(14).find(([start, slot]) => start > now && !isQuiet(minutesOf(slot.start)))?.[0] ?? null;
}

function scheduleView() {
  const { offsets, ...view } = schedule;
  return [200, { ...view, clockSet: !!robotClock, next: nextStart() }];
}

function putSchedule(body) {
  const next = { ...schedule, ...Object.fromEntries(['enabled', 'automatic', 'restMinutes', 'dailyLimit']
    .filter(key => body[key] !== undefined).map(key => [key, body[key]])) };
  const refuse = error => [400, { error }];
  if (typeof next.enabled !== 'boolean' || typeof next.automatic !== 'boolean') return refuse('invalid_request');
  if (body.slots !== undefined) {
    if (!Array.isArray(body.slots)) return refuse('invalid_request');
    if (body.slots.length > 8) return refuse('too_many_slots');
    for (const { start, days, minutes = null } of body.slots) {
      if (minutesOf(start) < 0) return refuse('slot_start_invalid');
      if (!(Number.isInteger(days) && days >= 1 && days <= 127)) return refuse('slot_days_invalid');
      if (minutes !== null && !validMinutes(minutes)) return refuse('slot_minutes_invalid');
    }
    next.slots = body.slots.map(({ start, days, minutes = null }) => ({ start, days, minutes }));
    if (next.slots.some((a, i) => next.slots.some((b, j) => j < i && a.start === b.start && (a.days & b.days)))) {
      return refuse('slot_duplicate');
    }
  }
  const within = (value, high) => Number.isInteger(value) && value >= 0 && value <= high;
  if (!within(next.restMinutes, 240)) return refuse('rest_time_out_of_range');
  if (!within(next.dailyLimit, 50)) return refuse('daily_limit_out_of_range');
  next.quietHours = { ...schedule.quietHours, ...body.quietHours };
  const quiet = next.quietHours;
  if (minutesOf(quiet.from) < 0 || minutesOf(quiet.to) < 0 || (quiet.enabled && quiet.from === quiet.to)) {
    return refuse('quiet_hours_invalid');
  }
  if (body.zone !== undefined && (body.zone !== schedule.zone || body.offsets !== undefined)) {
    if (!/^[A-Za-z0-9/_+-]{1,64}$/.test(body.zone) || !validOffsets(body.offsets)) return refuse('invalid_zone');
    Object.assign(next, { zone: body.zone, offsets: body.offsets });
  }
  schedule = next;
  if (robotClock && schedule.zone) Object.assign(robotClock, { zone: schedule.zone, offsets: schedule.offsets });
  return scheduleView();
}

// Seconds since the last Play session ended, for the Rest time.
function sinceLastSession() {
  const last = journal.findLast(e => e.what !== 'refused' && e.at);
  return last && last.at <= clockNowS() ? clockNowS() - last.at : Infinity;
}

setInterval(() => {
  if (!robotClock) return;
  const now = clockNowS();
  const last = scheduleLastS;
  scheduleLastS = now;
  if (last < 0 || now <= last || now - last > 60 || Math.floor(now / 60) === Math.floor(last / 60) || !schedule.enabled) return;
  const start = now - now % 60;
  const slot = starts(0).find(([s]) => s === start)?.[1];
  if (!slot) return;
  scheduleDone.add(start);
  if (robot.activity === 'playing') return;  // it carries on
  const refused = !schedule.automatic ? 'automatic_off' : isQuiet(minutesOf(slot.start)) ? 'quiet_hours'
    : !robot.settings.calibrated ? 'not_calibrated' : robot.activity !== 'idle' ? 'busy'
      : schedule.dailyLimit && sessionsToday() >= schedule.dailyLimit ? 'daily_limit'
        : sinceLastSession() + 30 < schedule.restMinutes * 60 ? 'rest_time' : null;
  commandSource = 'schedule';
  const own = robot.settings.sessionMinutes;
  if (refused) record('refused', refused);
  else play({ action: 'start', sessionMinutes: slot.minutes ?? own });
  robot.settings.sessionMinutes = own;  // a slot's duration isn't the Session duration
  commandSource = 'device_interface';
}, 250);

// Reports a Play session that stops early, like Robot::leavePlay.
function leavePlay(reason) {
  if (robot.activity === 'playing') record('stopped', reason);
}

// --- Play session (lib/robot_core Robot::startPlaySession and friends) ------------

const uniform = (low, high) => low + (high - low) * Math.random();

// One axis's next move: a target anywhere within the Travel limits, a speed
// within the Speed range.
function drawMove(axis) {
  const a = robot.settings.axes[axis];
  const { min, max } = travel(axis);
  return { target: uniform(min, max), speed: uniform(a.minSpeed, a.maxSpeed), pauseUntil: 0 };
}

function playView() {
  const playing = robot.activity === 'playing';
  return { active: playing, remaining: playing ? Math.max(0, Math.ceil((robot.play.endsAt - Date.now()) / 1000)) : 0,
    minutes: robot.settings.sessionMinutes };
}

const validMinutes = value => Number.isInteger(value) && value >= 1 && value <= 60;

function play(body) {
  if (body.action === 'start') {
    const minutes = body.sessionMinutes ?? robot.settings.sessionMinutes;
    if (!validMinutes(minutes)) return [400, { error: 'session_duration_out_of_range' }];
    if (!robot.settings.calibrated) { record('refused', 'not_calibrated'); return [409, { error: 'not_calibrated' }]; }
    if (['stowing', 'calibrating', 'tuning_speed'].includes(robot.activity)) {
      record('refused', 'busy');
      return [409, { error: 'busy' }];
    }
    record('started');
    robot.playSource = commandSource;
    robot.command = { horizontal: 0, vertical: 0 };
    robot.settings.sessionMinutes = minutes;
    robot.play = { endsAt: Date.now() + minutes * 60000,
      axes: { horizontal: drawMove('horizontal'), vertical: drawMove('vertical') } };
    robot.activity = 'playing';
  } else if (body.action === 'stop') {
    if (robot.activity === 'playing') { leavePlay('stop'); stow(true); }
  } else {
    return [400, { error: 'invalid_request' }];
  }
  return [200, playView()];
}

// Moves `value` toward `target` by at most `step`.
const approach = (value, target, step) => value + Math.max(-step, Math.min(step, target - value));

function travel(axis) {
  return robot.settings.calibrated ? robot.settings.axes[axis] : { min: 60, max: 120 };
}

setInterval(() => {
  if (Date.now() - robot.lastCommand > 500) robot.command = { horizontal: 0, vertical: 0 };
  const c = robot.calibration;
  if (robot.activity === 'calibrating') {
    if (c.step === 'sweep' || c.step === 'confirm') {
      const [h, v] = c.sweep[0] ?? [robot.position.horizontal, robot.position.vertical];
      robot.position.horizontal = approach(robot.position.horizontal, h, 1);
      robot.position.vertical = approach(robot.position.vertical, v, 1);
      if (c.sweep.length && robot.position.horizontal === h && robot.position.vertical === v) c.sweep.shift();
      if (c.step === 'sweep' && !c.sweep.length) c.step = 'confirm';
    } else {
      for (const axis of ['horizontal', 'vertical']) robot.position[axis] = approach(robot.position[axis], c.target[axis], 1);
    }
    return broadcast(state());
  }
  if (robot.activity === 'tuning_speed') {
    const t = robot.tuning;
    const { min, max } = travel(t.axis);
    if (t.target === 'accel') {
      // Short moves across the middle half, each from a stop (Robot::stepSpeedTuning).
      if (Date.now() < t.holdUntil) return broadcast(state());
      const quarter = (max - min) / 4;
      const goal = t.towardMax ? max - quarter : min + quarter;
      const left = Math.abs(goal - robot.position[t.axis]);
      const dt = 0.05;
      t.velocity = Math.min(t.speed, t.velocity + t.accel * dt, Math.sqrt(2 * t.accel * left));
      robot.position[t.axis] = approach(robot.position[t.axis], goal, Math.max(t.velocity * dt, 0.01));
      if (robot.position[t.axis] === goal) {
        t.towardMax = !t.towardMax;
        t.velocity = 0;
        t.holdUntil = Date.now() + 600;
      }
      return broadcast(state());
    }
    const target = t.towardMax ? max : min;
    robot.position[t.axis] = approach(robot.position[t.axis], target, t.speed * 0.05);
    if (robot.position[t.axis] === target) t.towardMax = !t.towardMax;
    return broadcast(state());
  }
  if (robot.activity === 'playing') {
    if (Date.now() >= robot.play.endsAt) {
      record('ended', null, robot.playSource);
      stow(true);
      return broadcast(state());
    }
    for (const axis of ['horizontal', 'vertical']) {
      const p = robot.play.axes[axis];
      if (p.pauseUntil) {
        if (Date.now() < p.pauseUntil) continue;
        robot.play.axes[axis] = drawMove(axis);
        continue;
      }
      robot.position[axis] = approach(robot.position[axis], p.target, p.speed * 0.05);
      if (robot.position[axis] === p.target) {
        const a = robot.settings.axes[axis];
        p.pauseUntil = Date.now() + uniform(a.pauseMin, a.pauseMax) * 1000;
      }
    }
    return broadcast(state());
  }
  if (robot.activity === 'stowing') {
    let done = true;
    for (const axis of ['horizontal', 'vertical']) {
      const target = robot.settings.axes[axis].stow;
      const step = robot.settings.axes[axis].maxSpeed * 0.05;
      const delta = target - robot.position[axis];
      robot.position[axis] += Math.max(-step, Math.min(step, delta));
      if (robot.position[axis] !== target) done = false;
    }
    if (done) robot.activity = 'idle';
    return broadcast(state());
  }
  for (const axis of ['horizontal', 'vertical']) {
    const a = robot.settings.axes[axis];
    const along = (robot.settings.playSpeed - 0.1) / 0.9;
    const speed = a.minSpeed + (a.maxSpeed - a.minSpeed) * along;
    const { min, max } = travel(axis);
    if (axis in robot.goto) {
      const target = Math.min(max, Math.max(min, robot.goto[axis]));
      robot.position[axis] = approach(robot.position[axis], target, speed * 0.05);
      if (robot.position[axis] === target) delete robot.goto[axis];
      continue;
    }
    const next = robot.position[axis] + robot.command[axis] * speed * 0.05;
    robot.position[axis] = Math.min(max, Math.max(min, next));
  }
  if (robot.activity === 'manual' && !robot.command.horizontal && !robot.command.vertical
    && !Object.keys(robot.goto).length) robot.activity = 'idle';
  broadcast(state());
}, 50);

function state() {
  return { t: 'state', h: round(robot.position.horizontal), v: round(robot.position.vertical),
    activity: robot.activity, held: robot.activity !== 'idle', playSpeed: robot.settings.playSpeed,
    calibrated: robot.settings.calibrated, calibration: robot.calibration.step, name: deviceName,
    sessionMinutes: robot.settings.sessionMinutes, sessionsToday: sessionsToday(),
    schedule: { enabled: schedule.enabled, automatic: schedule.automatic, next: nextStart() },
    ...(robot.activity === 'tuning_speed' ? { tuning: tuningView() } : {}),
    ...(robot.activity === 'playing' ? { play: { remaining: playView().remaining } } : {}) };
}

const round = value => Math.round(value * 10) / 10;

function onMessage(message) {
  if (message.t === 'move' && robot.activity !== 'stowing') {
    robot.calibration.step = 'none';
    leavePlay('manual_control');
    robot.play = null;  // Manual control ends a Play session, without Stow
    robot.command = { horizontal: clampUnit(message.h), vertical: clampUnit(message.v) };
    robot.goto = {};
    robot.activity = 'manual';
    robot.lastCommand = Date.now();
  } else if (message.t === 'stop') {
    robot.command = { horizontal: 0, vertical: 0 };
  } else if (message.t === 'stow') {
    stow();
  }
}

// Manual control by position, like the MQTT position command: clamped into
// the Travel limits, ends a Play session without Stow, ignored while stowing.
function position(body) {
  if (!['horizontal', 'vertical'].includes(body?.axis) || typeof body.degrees !== 'number'
    || !Number.isFinite(body.degrees)) return [400, { error: 'invalid_request' }];
  if (robot.activity !== 'stowing') {
    if (robot.activity !== 'manual') robot.command = { horizontal: 0, vertical: 0 };
    robot.calibration.step = 'none';
    robot.tuning = null;
    leavePlay('manual_control');
    robot.play = null;
    robot.goto[body.axis] = Math.max(0, Math.min(180, body.degrees));
    robot.activity = 'manual';
  }
  return [202, {}];
}

function stow(quiet = false) {
  if (!quiet) leavePlay('stow');
  robot.goto = {};
  robot.play = null;
  robot.calibration.step = 'none';
  robot.command = { horizontal: 0, vertical: 0 };
  robot.activity = 'stowing';
}

// Robot::pressStopButton: Stows from any activity, except during a Stow.
function pressStopButton() {
  if (hardware.stopButtonPin === null) return [404, { error: 'not_found' }];
  commandSource = 'stop_button';
  if (robot.activity !== 'stowing') stow();
  return [202, {}];
}

const clampUnit = value => Math.max(-1, Math.min(1, Number(value) || 0));

function putSettings(body) {
  if ('channel' in body && !['stable', 'beta'].includes(body.channel)) return [400, { error: 'invalid_channel' }];
  if ('channel' in body) channel = body.channel;
  const { channel: _, ...rest } = body;
  body = rest;
  const next = structuredClone(robot.settings);
  if (typeof body.playSpeed === 'number') next.playSpeed = body.playSpeed;
  if ('sessionMinutes' in body) next.sessionMinutes = body.sessionMinutes;
  for (const axis of ['horizontal', 'vertical']) Object.assign(next.axes[axis], body.axes?.[axis] ?? {});
  if (next.playSpeed < 0.1 || next.playSpeed > 1) return [400, { error: 'play_speed_out_of_range' }];
  if (!validMinutes(next.sessionMinutes)) return [400, { error: 'session_duration_out_of_range' }];
  for (const axis of ['horizontal', 'vertical']) {
    const a = next.axes[axis];
    if (a.min >= a.max) return [400, { error: 'travel_order', axis }];
    if (a.stow < a.min || a.stow > a.max) return [400, { error: 'stow_out_of_travel', axis }];
    if (a.maxSpeed < 10 || a.maxSpeed > 360) return [400, { error: 'speed_out_of_range', axis }];
    if (a.minSpeed < 1 || a.minSpeed >= a.maxSpeed) return [400, { error: 'min_speed_out_of_range', axis }];
    if (!(a.pauseMin >= 0 && a.pauseMin <= 60 && a.pauseMax >= 0 && a.pauseMax <= 60)) {
      return [400, { error: 'pause_out_of_range', axis }];
    }
    if (a.pauseMin > a.pauseMax) return [400, { error: 'pause_order', axis }];
  }
  robot.settings = next;
  return [200, { ...robot.settings, channel: channelNow() }];
}

// --- HTTP ---------------------------------------------------------------------

const API = {
  'GET /api/settings': () => [200, { ...robot.settings, channel: channelNow() }],
  'POST /api/update/available': body => {
    if (typeof body.version !== 'string') return [400, { error: 'invalid_request' }];
    available = { version: body.version, notes: body.version ? String(body.notes ?? '') : '' };
    console.log(`[update] latest version reported: ${available.version || '(none)'}`);
    return [200, available];
  },
  'PUT /api/settings': putSettings,
  'GET /api/info': () => [200, info()],
  'GET /api/auth': (body, url, request) => [200, { enabled: !!pin, authorized: authorized(request), lockedFor: 0 }],
  'POST /api/auth/unlock': body => {
    if (Date.now() < lockedUntil) return [429, { error: 'locked_out', retryAfter: Math.ceil((lockedUntil - Date.now()) / 1000) }];
    if (!pin || body.pin !== pin) {
      if (++wrongPins >= 5) {
        lockedUntil = Date.now() + 30000;
        return [429, { error: 'wrong_pin', retryAfter: 30 }];
      }
      return [401, { error: 'wrong_pin' }];
    }
    wrongPins = 0;
    const token = Math.random().toString(16).slice(2);
    tokens.add(token);
    return [200, { token }];
  },
  'PUT /api/auth/pin': body => {
    const next = String(body.pin ?? '');
    if (next && !/^[0-9]{4,8}$/.test(next)) return [400, { error: 'invalid_pin' }];
    pin = next;
    tokens.clear();
    if (!pin) return [200, { enabled: false }];
    const token = Math.random().toString(16).slice(2);
    tokens.add(token);
    return [200, { enabled: true, token }];
  },
  'PUT /api/device': body => {
    const name = String(body.name ?? '').trim();
    if (!name || new TextEncoder().encode(name).length > 32 || !/[a-z0-9]/i.test(name.normalize('NFD'))) {
      return [400, { error: 'invalid_name' }];
    }
    deviceName = name;
    return [200, { name, hostname: info().hostname, restart: true }];
  },
  'GET /api/mqtt': () => [200, mqtt],
  'GET /api/remote-access': () => [200, remoteView()],
  'PUT /api/remote-access': putRemote,
  'PUT /api/mqtt': body => {
    const next = { ...mqtt, ...body };
    if (next.enabled && !next.host) return [400, { error: 'mqtt_host_required' }];
    if (next.port < 1 || next.port > 65535) return [400, { error: 'mqtt_port_invalid' }];
    if ('password' in body) next.passwordSet = !!body.password;
    delete next.password;
    // No broker here: pretend it fails, which exercises the error display.
    mqtt = { ...next, connected: false, error: next.enabled ? 'unreachable' : '' };
    return [200, mqtt];
  },
  'GET /api/camera': () => [200, cameraView()],
  'PUT /api/camera': putCamera,
  'GET /api/camera/search': () => [200, cameraSearch],
  'POST /api/camera/search': searchCameras,
  'POST /api/camera/search/read': readOnvifCamera,
  'GET /api/hardware': () => [200, hardware],
  'PUT /api/hardware': putHardware,
  'GET /api/calibration': () => [200, calibrationView()],
  'POST /api/calibration': calibrate,
  'GET /api/speed-tuning': () => [200, tuningView()],
  'POST /api/speed-tuning': speedTuning,
  'POST /api/stow': () => { stow(); return [202, {}]; },
  'POST /dev-stop-button': pressStopButton,
  'POST /api/position': position,
  'GET /api/play': () => [200, playView()],
  'GET /api/journal': journalView,
  'POST /api/time': setTime,
  'GET /api/schedule': scheduleView,
  'PUT /api/schedule': putSchedule,
  'POST /api/play': play,
  // HOTSPOT=1 simulates a robot on its setup hotspot, with no internet on the phone.
  'GET /api/wifi/status': () => [200, wifiStatus()],
  'GET /api/diagnostics/pending': () => [200, pendingReport ? { pending: true, ...pendingReport } : { pending: false }],
  'PUT /api/diagnostics/pending': body => {
    if (!body.description) return [400, { error: 'invalid_request' }];
    pendingReport = { description: String(body.description).slice(0, 600), report: diagnostics(false) };
    return [200, { pending: true }];
  },
  'DELETE /api/diagnostics/pending': () => { pendingReport = null; return [200, { pending: false }]; },
  'GET /api/wifi/networks': () => {
    // Answers "scanning" once in two, like the robot's background scan.
    scanToggle = !scanToggle;
    if (scanToggle) return [200, { scanning: true }];
    return [200, { scanning: false, networks: [
      { ssid: 'Livebox-84B0', rssi: -57, secure: true }, { ssid: 'Simulated', rssi: -50, secure: true },
      { ssid: 'Guest', rssi: -72, secure: false }, { ssid: 'Simulated', rssi: -80, secure: true },
      { ssid: 'A very long network name that does not fit on a phone screen', rssi: -90, secure: true }] }];
  },
};

const server = createServer(async (request, response) => {
  const url = new URL(request.url, 'http://localhost');
  if (request.method === 'POST' && url.pathname === '/api/update') {
    let size = 0;
    for await (const chunk of request) size += chunk.length;  // pretend to flash it
    if (!authorized(request)) return send(response, 401, { error: 'pin_required' });
    if (viaRemote() && request.headers['x-remote-confirm'] !== '1') {
      return send(response, 428, { error: 'remote_confirm_required', detail: '' });
    }
    console.log(`[update] received ${size} bytes`);
    // "Restart" on the offered version: unreachable for a few seconds.
    restartingUntil = Date.now() + 5000;
    setTimeout(() => {
      if (FEED && FEED !== 'offline') firmwareVersion = FEED;
      startedAt = Date.now();
      available = { version: '', notes: '' };
    }, 1000);
    return send(response, 200, { ok: true, restart: true });
  }
  if (Date.now() < restartingUntil && url.pathname.startsWith('/api/')) return request.socket.destroy();
  if (url.pathname === '/update.js' && FEED) {
    // The page's feed constant, pointed at the local feed.
    const code = (await readFile(join(WEB, 'update.js'), 'utf8'))
      .replace(/const FEED_URL = '[^']*';/, `const FEED_URL = '${FEED === 'offline' ? '/dev-feed/offline.json' : FEED_PATH}';`);
    response.writeHead(200, { 'Content-Type': 'text/javascript' });
    return response.end(code);
  }
  if (url.pathname.startsWith('/dev-feed/')) {
    if (FEED === 'offline' || !FEED) return send(response, 404, { error: 'not_found' });
    if (url.pathname === FEED_PATH) return send(response, 200, feed());
    // A fake app image: ESP magic byte, chip id 0 (ESP32) at offset 12.
    const image = Buffer.alloc(1200 * 1024, 0xff);
    image[0] = 0xe9;
    image[12] = 0;
    image[13] = 0;
    response.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Content-Length': image.length });
    return setTimeout(() => response.end(image), 800);
  }
  if (url.pathname === '/api/camera/stream' && request.method === 'GET') return relayCamera(request, response);
  const cameraPath = url.pathname.replace('/dev-camera/locked/', '/dev-camera/');
  if (cameraPath !== url.pathname) {
    const expected = `Basic ${Buffer.from(`${CAMERA_LOGIN.user}:${CAMERA_LOGIN.password}`).toString('base64')}`;
    if (request.headers.authorization !== expected) {
      response.writeHead(401, { 'WWW-Authenticate': 'Basic realm="dev-camera"', 'Content-Type': 'text/plain' });
      return response.end('Unauthorized');
    }
  }
  if (cameraPath === CAMERA_PATHS.snapshot) {
    response.writeHead(200, { 'Content-Type': 'image/jpeg', 'Cache-Control': 'no-store' });
    return response.end(cameraFrame());
  }
  if (cameraPath === CAMERA_PATHS.stream) {
    response.writeHead(200, { 'Content-Type': 'multipart/x-mixed-replace; boundary=frame', 'Cache-Control': 'no-store' });
    const timer = setInterval(() => {
      const jpeg = cameraFrame();
      response.write(`--frame\r\nContent-Type: image/jpeg\r\nContent-Length: ${jpeg.length}\r\n\r\n`);
      response.write(jpeg);
      response.write('\r\n');
    }, 100);
    request.on('close', () => clearInterval(timer));
    return;
  }
  if (request.method === 'POST' && url.pathname === '/api/wifi') {
    // Form-encoded, like the robot's.
    let body = '';
    for await (const chunk of request) body += chunk;
    if (!authorized(request)) return send(response, 401, { error: 'pin_required' });
    const [code, result] = changeWifi(new URLSearchParams(body));
    if (typeof result === 'string') { response.writeHead(code, { 'Content-Type': 'text/plain' }); return response.end(result); }
    return send(response, code, result);
  }
  if (request.method === 'GET' && url.pathname === '/api/diagnostics') {
    response.writeHead(200, { 'Content-Type': 'text/plain; charset=utf-8' });
    return response.end(diagnostics(url.searchParams.get('full') === '1'));
  }
  const route = API[`${request.method} ${url.pathname}`];
  if (route) {
    let body = '';
    for await (const chunk of request) body += chunk;
    let parsed = {};
    try { parsed = body ? JSON.parse(body) : {}; } catch { return send(response, 400, { error: 'invalid_json' }); }
    const key = `${request.method} ${url.pathname}`;
    const settingsChange = key === 'PUT /api/settings'
      && (!Object.keys(parsed).length || Object.keys(parsed).some(k => k !== 'playSpeed' && k !== 'sessionMinutes'));
    if ((PROTECTED.has(key) || settingsChange) && !authorized(request)) return send(response, 401, { error: 'pin_required' });
    commandSource = request.headers['x-catwandconnect-client'] === 'home_assistant'
      ? 'home_assistant_native' : 'device_interface';
    const [code, result] = route(parsed, url, request);
    return send(response, code, result);
  }

  const path = url.pathname === '/' ? '/index.html' : url.pathname;
  const file = normalize(join(WEB, path));
  if (!file.startsWith(WEB)) return send(response, 404, { error: 'not_found' });
  try {
    const data = await readFile(file);
    response.writeHead(200, { 'Content-Type': TYPES[extname(file)] || 'application/octet-stream' });
    response.end(data);
  } catch {
    send(response, 404, { error: 'not_found' });
  }
});

// A Diagnostic report shaped like the robot's (lib/diagnostics), for UI work.
function remoteReport(full) {
  const r = remoteView();
  const words = { off: 'off', connecting: 'connecting', connected: "connected to the owner's server", connected_direct: 'connected directly',
    connected_relay: 'connected through the relay', key_expired: 'key expired, a new key is needed',
    error: 'error, retrying', unsupported: 'needs a board with PSRAM', restart_required: 'restarting the robot to start it' };
  if (r.state === 'off' || r.state === 'unsupported') return `Remote access: ${words[r.state]}\n`;
  const selfHosted = r.managementUrl && r.managementUrl !== NETBIRD_CLOUD ? ', self-hosted' : '';
  let text = `Remote access: ${words[r.state]} (${r.provider}${selfHosted})\n`;
  if (r.address) text += `Remote access address: ${full ? r.address : `<${{ netbird: 'netbird', wireguard: 'wireguard' }[r.provider] || 'tailnet'}-ip>`} (${r.deviceName})\n`;
  if (r.keyExpiry) text += `Remote access key expires: ${new Date(r.keyExpiry * 1000).toISOString().slice(0, 10)}\n`;
  return text;
}

function diagnostics(full) {
  const i = info();
  const hide = (value, label) => (full ? value : `<${label}>`);
  const s = i.uptime;
  return `CatWandConnect diagnostic report
Redacted: ${full ? 'no' : 'yes'}

Name: ${i.name === 'CatWandConnect' ? i.name : hide(i.name, 'name')}
Address: http://${i.name === 'CatWandConnect' ? i.hostname.replace(/\.local$/, '') : hide(i.hostname.replace(/\.local$/, ''), 'hostname')}.local/
Firmware: ${i.version}
Chip: ${i.chip} rev ${i.chipRevision}, ${i.cores} x ${i.cpuMhz} MHz, ${i.flashMb} MB flash
Device ID: ${DEVICE_ID}
Last reset: power-on
Running for: ${Math.floor(s / 86400)} d ${Math.floor(s % 86400 / 3600)} h ${Math.floor(s % 3600 / 60)} min (${s} s)
Free memory: ${Math.floor(i.freeHeap / 1024)} KB (lowest ${Math.floor(i.freeHeap / 1024) - 20} KB)
Chip temperature: ${i.temperature.toFixed(1)} C
Settings PIN: ${pin ? 'on' : 'off'}

Wi-Fi: connected, signal ${i.rssi} dBm
Wi-Fi network: ${hide(i.ssid, 'wifi-network')}
IP address: ${hide(i.ip, 'ip')}
MAC address: ${hide(i.mac, 'mac')}
Home Assistant (MQTT): ${mqtt.enabled ? 'enabled, not connected' : 'disabled'}
${remoteReport(full)}Camera: ${camera.address ? `${camera.mode}, ${hide(camera.address, 'camera')}, ${cameraRelayed() ? 'through the robot' : 'loaded by the phone'}${camera.user ? `, login saved (${hide(camera.user, 'camera-user')})` : ''}` : 'none'}

Settings: ${JSON.stringify(robot.settings)}
Hardware: ${JSON.stringify(hardware)}

Recent log:
[    0.012] CatWandConnect ${i.version} starting, last reset: power-on
[    1.204] [wifi] connecting to "${hide(i.ssid, 'wifi-network')}"
[    3.410] [wifi] connected, open http://${hide(i.ip, 'ip')}/ or http://${i.hostname}/
`;
}

// --- Fake camera: a tiny baseline JPEG encoder ----------------------------------
//
// Grayscale, one flat shade per 8x8 block (DC coefficients only), so it needs
// no DCT: a 320x240 picture of a floor with the wand's tip where the
// simulated robot points it.

const CAM_W = 40;  // blocks across
const CAM_H = 30;

function cameraShades() {
  const shades = [];
  const tipX = ((robot.position.horizontal - 0) / 180) * (CAM_W - 1);
  const tipY = (1 - robot.position.vertical / 180) * (CAM_H - 1);
  for (let y = 0; y < CAM_H; y++) {
    for (let x = 0; x < CAM_W; x++) {
      const floor = 60 + (y / CAM_H) * 50 + ((x + y) % 2) * 6;
      const d = Math.hypot(x - tipX, y - tipY);
      shades.push(d < 2.2 ? 235 : floor);
    }
  }
  return shades;
}

function cameraFrame() {
  const bytes = [];
  const segment = (marker, data) => bytes.push(0xff, marker, (data.length + 2) >> 8, (data.length + 2) & 255, ...data);
  bytes.push(0xff, 0xd8);  // SOI
  segment(0xdb, [0, ...new Array(64).fill(1)]);  // DQT: all ones
  segment(0xc0, [8, 0, CAM_H * 8, (CAM_W * 8) >> 8, (CAM_W * 8) & 255, 1, 1, 0x11, 0]);  // SOF0, one component
  // DHT: the standard luminance DC table, and an AC table holding only EOB (code "0").
  segment(0xc4, [0x00, 0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, ...Array.from({ length: 12 }, (_, i) => i)]);
  segment(0xc4, [0x10, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x00]);
  segment(0xda, [1, 1, 0x00, 0, 63, 0]);  // SOS
  const DC_CODES = ['00', '010', '011', '100', '101', '110', '1110', '11110', '111110', '1111110', '11111110', '111111110'];
  let bits = '';
  let previous = 0;
  for (const shade of cameraShades()) {
    const dc = Math.round((shade - 128) * 8);  // DC of a flat block, quantised by 1
    const diff = dc - previous;
    previous = dc;
    const size = diff === 0 ? 0 : Math.floor(Math.log2(Math.abs(diff))) + 1;
    bits += DC_CODES[size];
    if (size) bits += (diff > 0 ? diff : diff + (1 << size) - 1).toString(2).padStart(size, '0');
    bits += '0';  // EOB
  }
  bits = bits.padEnd(Math.ceil(bits.length / 8) * 8, '1');
  for (let i = 0; i < bits.length; i += 8) {
    const byte = parseInt(bits.slice(i, i + 8), 2);
    bytes.push(byte);
    if (byte === 0xff) bytes.push(0);  // byte stuffing
  }
  bytes.push(0xff, 0xd9);  // EOI
  return Buffer.from(bytes);
}

function send(response, code, body) {
  response.writeHead(code, { 'Content-Type': 'application/json' });
  response.end(JSON.stringify(body));
}

// --- Minimal WebSocket (RFC 6455, text frames only) -----------------------------

const sockets = new Set();

server.on('upgrade', (request, socket) => {
  if (request.url !== '/ws') return socket.destroy();
  const accept = createHash('sha1')
    .update(request.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  socket.write('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n' +
    `Sec-WebSocket-Accept: ${accept}\r\n\r\n`);
  sockets.add(socket);
  socket.write(frame(JSON.stringify(state())));

  let buffer = Buffer.alloc(0);
  socket.on('data', chunk => {
    buffer = Buffer.concat([buffer, chunk]);
    for (;;) {
      const parsed = unframe(buffer);
      if (!parsed) break;
      buffer = buffer.subarray(parsed.length);
      if (parsed.opcode === 8) return socket.end();
      if (parsed.opcode === 1) {
        try { onMessage(JSON.parse(parsed.text)); } catch { /* ignore malformed messages */ }
      }
    }
  });
  const drop = () => {
    sockets.delete(socket);
    robot.command = { horizontal: 0, vertical: 0 };  // dead-man rule
  };
  socket.on('close', drop);
  socket.on('error', drop);
});

function frame(text) {
  const payload = Buffer.from(text);
  const header = payload.length < 126
    ? Buffer.from([0x81, payload.length])
    : Buffer.from([0x81, 126, payload.length >> 8, payload.length & 255]);
  return Buffer.concat([header, payload]);
}

function unframe(buffer) {
  if (buffer.length < 2) return null;
  const opcode = buffer[0] & 0x0f;
  let length = buffer[1] & 0x7f;
  let offset = 2;
  if (length === 126) {
    if (buffer.length < 4) return null;
    length = buffer.readUInt16BE(2);
    offset = 4;
  }
  const masked = buffer[1] & 0x80;
  const mask = masked ? buffer.subarray(offset, offset + 4) : null;
  if (masked) offset += 4;
  if (buffer.length < offset + length) return null;
  const payload = Buffer.from(buffer.subarray(offset, offset + length));
  if (mask) for (let i = 0; i < payload.length; i++) payload[i] ^= mask[i % 4];
  return { opcode, text: payload.toString(), length: offset + length };
}

function broadcast(message) {
  const data = frame(JSON.stringify(message));
  for (const socket of sockets) socket.write(data);
}

server.listen(PORT, () => console.log(`Simulated CatWandConnect at http://localhost:${PORT}/`));