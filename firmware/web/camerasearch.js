// Settings → Hardware → Camera: "Search for cameras" (/api/camera/search,
// docs/api.md). The robot lists the ONVIF cameras of the home network, the
// owner picks one, types its login and picks a stream: the address fields
// below are filled in, and saved as usual. Whatever fails, the address can
// still be typed by hand.
//
// Names and addresses come from the network: always as text, never as HTML.
const CameraSearch = (() => {
  const POLL_MS = 600;
  const $ = id => document.getElementById(`camera-search-${id}`);
  let robot = { relayAvailable: () => false, rtspAvailable: () => false, fill: () => {} };
  let camera = null;  // the one picked in the list

  function status(kind, text) {
    $('status').dataset.kind = kind;
    $('status').textContent = text;
  }

  function show({ list = false, login = false, streams = false, other = false, report = false }) {
    $('list').hidden = !list;
    $('login').hidden = !login;
    $('streams').hidden = !streams;
    $('other').hidden = !other;
    $('report').hidden = !report;
  }

  function busy(on) {
    for (const id of ['start', 'ask', 'read']) $(id).disabled = on;
  }

  function errorText(error) {
    const own = `camera.search.error.${error}`;
    return I18n.t(I18n.t(own) !== own ? own : `error.${error}`);
  }

  // Starts a request and follows it to its end; null when it went wrong,
  // which has then been said.
  async function follow(path, body, waiting) {
    busy(true);
    status('', I18n.t(waiting));
    try {
      let { ok, data } = await Api.call('POST', path, body);
      while (ok && ['searching', 'reading'].includes(data.state)) {
        await new Promise(resolve => setTimeout(resolve, POLL_MS));
        ({ ok, data } = await Api.call('GET', '/api/camera/search'));
      }
      if (ok && data.state === 'done') return data;
      status(data.error === 'pin_required' ? '' : 'error', data.error === 'pin_required' ? '' : errorText(data.error));
    } catch {
      status('error', I18n.t('camera.search.error.lost'));
    } finally {
      busy(false);
    }
    return null;
  }

  // A line of a list: a title, details under it, and what a tap does (none:
  // it can't be chosen).
  function line(title, details, onPick) {
    const item = document.createElement('li');
    const box = document.createElement(onPick ? 'button' : 'div');
    box.className = 'camera-choice';
    for (const [name, text] of [['strong', title], ['span', details]]) {
      const part = document.createElement(name);
      part.textContent = text;
      box.append(part);
    }
    if (onPick) {
      box.type = 'button';
      box.setAttribute('aria-pressed', 'false');
      box.addEventListener('click', () => {
        for (const other of item.parentElement.querySelectorAll('button')) other.setAttribute('aria-pressed', String(other === box));
        onPick();
      });
    }
    item.append(box);
    return item;
  }

  const cameraName = c => c.name || c.hardware || c.address;

  function pick(chosen) {
    camera = chosen;
    show({ list: true, login: true, other: true });
    $('login-title').textContent = I18n.t('camera.search.login', { camera: cameraName(chosen) });
    status('', '');
    $('user').value = '';
    $('password').value = '';
    $('user').focus();
  }

  async function search(body) {
    show({ other: !!body.address });
    const data = await follow('/api/camera/search', body, 'camera.search.searching');
    if (!data) return show({ other: true, report: true });
    $('list').replaceChildren(...data.cameras.map(c =>
      line(cameraName(c), [c.name && c.hardware !== c.name ? c.hardware : '', c.address].filter(Boolean).join(' · '), () => pick(c))));
    const found = data.cameras.length;
    show({ list: found > 0, other: true, report: !found });
    if (found) status('ok', I18n.t(found === 1 ? 'camera.search.found_one' : 'camera.search.found', { count: found }));
    else status('error', I18n.t(body.address ? 'camera.search.none_there' : 'camera.search.none'));
  }

  const CODECS = { h264: 'H.264', h265: 'H.265', jpeg: 'JPEG', mpeg4: 'MPEG-4' };

  function sizeText(stream) {
    return [stream.width && stream.height ? `${stream.width} × ${stream.height}` : '',
      stream.fps ? I18n.t('camera.search.fps', { fps: stream.fps }) : ''].filter(Boolean).join(' · ');
  }

  // Why a stream can't be chosen, "" when it can.
  function problem(stream) {
    if (stream.codec === 'h265') return 'camera.search.h265';
    if (!stream.playable) return 'camera.search.codec';
    if (!stream.address) return stream.loginInside ? 'camera.search.login_inside' : 'camera.search.no_address';
    return robot.rtspAvailable() ? '' : 'camera.search.needs_psram';
  }

  // The one snapshot worth offering: the recommended stream's, else the
  // smallest of a readable size. Without PSRAM, only one that needs no login.
  function bestSnapshot(streams) {
    const lines = s => Math.min(s.width, s.height);
    return streams.filter(s => s.snapshot && (robot.relayAvailable() || !s.snapshotLogin))
      .sort((a, b) => b.recommended - a.recommended || (lines(b) >= 350) - (lines(a) >= 350) || lines(a) - lines(b))[0];
  }

  function choose(address, mode, login) {
    robot.fill({ address, mode, user: login ? $('user').value.trim() : '', password: login ? $('password').value : '' });
    status('ok', I18n.t('camera.search.filled'));
  }

  function showStreams(streams) {
    const items = streams.map(stream => {
      const why = problem(stream);
      const details = [CODECS[stream.codec] || '?', sizeText(stream), stream.recommended && !why ? I18n.t('camera.search.recommended') : '']
        .filter(Boolean).join(' · ');
      return line(stream.name || I18n.t('camera.search.stream'), why ? `${details}. ${I18n.t(why)}` : details,
        why ? null : () => choose(stream.address, 'stream', true));
    });
    const snapshot = bestSnapshot(streams);
    if (snapshot) {
      items.push(line(I18n.t('camera.mode.snapshot'), sizeText(snapshot),
        () => choose(snapshot.snapshot, 'snapshot', snapshot.snapshotLogin)));
    } else if (streams.some(s => s.snapshot)) {
      items.push(line(I18n.t('camera.mode.snapshot'), I18n.t('camera.search.snapshot_login')));
    }
    $('streams').replaceChildren(...items);
    const usable = !!$('streams').querySelector('button');
    show({ list: true, streams: true, other: true, report: !usable });
    status(usable ? 'ok' : 'error', I18n.t(usable ? 'camera.search.pick_stream' : 'camera.search.none_usable'));
  }

  async function read() {
    const login = { user: $('user').value.trim(), password: $('password').value };
    show({ list: true, login: true, other: true });
    const data = await follow('/api/camera/search/read', { address: camera.address, ...login }, 'camera.search.reading');
    if (data?.camera) return showStreams(data.camera.streams);
    show({ list: true, login: true, other: true, report: true });
  }

  // `relayAvailable()`: whether this board has PSRAM; `rtspAvailable()`:
  // whether it relays rtsp:// too; `fill(camera)` puts the
  // choice in the address fields.
  function init(options) {
    robot = options;
    $('start').addEventListener('click', () => search({}));
    // Their inputs sit inside the camera form but belong to these two, so
    // that Enter asks the camera instead of saving.
    $('by-address').addEventListener('submit', event => {
      event.preventDefault();
      search({ address: $('address').value.trim() });
    });
    $('by-login').addEventListener('submit', event => {
      event.preventDefault();
      read();
    });
    $('hand').addEventListener('click', () => document.getElementById('camera-address').focus());
  }

  return { init };
})();
