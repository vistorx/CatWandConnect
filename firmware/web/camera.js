// Camera on the main screen: the image of an IP camera behind the joystick
// (GET /api/camera, docs/camera.md). When the robot relays it (`relayed`),
// the page reads it from the robot (/api/camera/stream, a relative address,
// so it works at home and through Remote access alike) and draws each image
// itself, so it knows when images stop coming; otherwise the browser loads it
// straight from the camera's address. A JPEG snapshot is fetched again about
// every second. An RTSP camera's H.264 comes through the robot as a live MP4,
// shown by video.js in a <video> at the same place. Whether the image shows is
// remembered per phone.
const Camera = (() => {
  const STORAGE_KEY = 'cwc.camera';  // 'hidden': joystick only
  const SNAPSHOT_MS = 1000;
  const RELAY_URL = '/api/camera/stream';
  const RETRY_MS = 5000;         // longest wait between two tries
  const RETRY_RARELY_MS = 30000;  // for what won't change by itself (RARELY)
  // A refused login (don't get the robot locked out of the camera), and videos
  // that can't be shown.
  const RARELY = ['camera_auth', 'camera_h265', 'camera_codec', 'camera_too_large', 'video_unsupported'];
  const STALE_MS = 6000;         // no new image for that long: say so
  const SILENT_MS = 12000;       // not a byte for that long (the robot gives up after 10 s): try again
  // An RTSP camera may need another transport, then only starts at its next
  // key image: the robot gives it more time.
  const RTSP_FIRST_MS = 15000;
  const RTSP_SILENT_MS = 28000;
  const MAX_FRAME_BYTES = 8 * 1024 * 1024;

  let config = { address: '', mode: 'stream', relayed: false };
  let running = false;    // the owner wants the image, even while the page is hidden
  let session = 0;        // one per start or pause; an older one's requests stop
  let request = null;     // AbortController of the relayed request
  let retryTimer = null;  // the next try, or the next snapshot
  let watchTimer = null;
  let fresh = 0;          // when the last image showed (or the first was asked for)
  let asked = 0;          // when the last direct snapshot was asked for
  let failures = 0;       // tries since the last image
  let frameUrl = '';      // the relayed image being decoded (object URL)
  let nextFrame = null;   // the newest one that arrived meanwhile (Blob)
  let video = null;       // video.js's player, for an RTSP camera
  let seen = false;       // an image showed since start()

  const el = id => document.getElementById(id);
  const rtsp = () => /^rtsp:/i.test(config.address);

  function hiddenByOwner() {
    try {
      return localStorage.getItem(STORAGE_KEY) === 'hidden';
    } catch {
      return false;
    }
  }

  function remember(hidden) {
    try {
      if (hidden) localStorage.setItem(STORAGE_KEY, 'hidden');
      else localStorage.removeItem(STORAGE_KEY);
    } catch {
      // Private browsing: the choice lasts until the page is reloaded.
    }
  }

  // Past the browser's cache.
  const again = url => `${url}${url.includes('?') ? '&' : '?'}_=${Date.now()}`;

  function later(action, delay) {
    clearTimeout(retryTimer);
    retryTimer = setTimeout(action, delay);
  }

  function dropFrame() {
    if (frameUrl) URL.revokeObjectURL(frameUrl);
    frameUrl = '';
    nextFrame = null;
    el('camera').removeAttribute('src');
    if (video) video.close();
    video = null;
  }

  // The <img> or the <video>, at the same place; neither when `name` is ''.
  function use(name) {
    for (const id of ['camera', 'camera-video']) el(id).hidden = id !== name;
  }

  const markFailed = failed => ['camera', 'camera-video'].forEach(id => el(id).classList.toggle('failed', failed));

  // Closes every connection: some cameras serve only one image at a time, and
  // the robot relays only two.
  function halt() {
    session++;
    if (request) request.abort();
    request = null;
    clearTimeout(retryTimer);
    clearInterval(watchTimer);
    dropFrame();
    markFailed(true);  // no old image until a new one shows
  }

  function start() {
    halt();
    running = true;
    use('camera');
    el('camera-error').hidden = true;
    if (document.hidden) return;  // visibilitychange starts it
    // Saved on another board: without PSRAM there is no way to show it.
    if (rtsp() && !config.relayed) return fail(I18n.t('error.camera_rtsp_unsupported'));
    failures = 0;
    seen = false;
    fresh = Date.now();
    watchTimer = setInterval(watch, 1000);
    if (config.relayed) relay(session);
    // Not at once: Chrome would keep the connection halt() just let go, dead
    // or not.
    else later(loadDirect, 100);
  }

  function stop() {
    halt();
    running = false;
    use('');
    el('camera-error').hidden = true;
  }

  // /ws is back after a cut (robot restarted, Wi-Fi lost). A direct stream
  // gives no sign that it died with it, so load it again; a relayed one
  // only when it has a problem.
  function reconnected() {
    if (running && (!config.relayed || !el('camera-error').hidden)) start();
  }

  function fail(text = I18n.t('camera.error')) {
    markFailed(true);  // no broken-image icon, no old image
    if (el('camera-error-text').textContent !== text) el('camera-error-text').textContent = text;
    el('camera-error').hidden = false;
  }

  function watch() {
    // The browser tells nothing about a direct stream after its first image.
    if (!config.relayed && config.mode === 'stream') return;
    if (Date.now() - fresh > (rtsp() && !seen ? RTSP_FIRST_MS : STALE_MS) && el('camera-error').hidden) fail();
    if (!config.relayed && Date.now() - asked > SILENT_MS) loadDirect();
  }

  // --- Straight from the camera -------------------------------------------------

  function loadDirect() {
    asked = Date.now();
    el('camera').src = config.mode === 'snapshot' ? again(config.address) : config.address;
  }

  // --- Through the robot --------------------------------------------------------

  // One connection at a time, again and again: a stream until it ends, a
  // snapshot every second.
  async function relay(mine) {
    while (mine === session) {
      let pause = SNAPSHOT_MS;
      try {
        await readImages(mine);
      } catch (error) {
        if (mine !== session) return;
        const key = `camera.error.${error.reason}`;
        dropFrame();
        fail(I18n.t(key) !== key ? I18n.t(key) : undefined);
        pause = RARELY.includes(error.reason) ? RETRY_RARELY_MS
          : error.reason ? RETRY_MS : Math.min(RETRY_MS, 1000 * 2 ** failures);
        failures++;
      }
      if (mine !== session) return;
      await new Promise(resolve => later(resolve, pause));
    }
  }

  // Shows the images of one answer. Throws when it fails, stalls or is a
  // stream that ended, with the robot's `reason` when it gave one
  // (wrong login, camera off, too many phones).
  async function readImages(mine) {
    const controller = new AbortController();
    request = controller;
    let silence = null;
    const heard = () => {
      clearTimeout(silence);
      silence = setTimeout(() => controller.abort(), rtsp() ? RTSP_SILENT_MS : SILENT_MS);
    };
    heard();
    try {
      const response = await fetch(again(RELAY_URL), { signal: controller.signal, cache: 'no-store' });
      if (!response.ok) {
        let reason = '';
        try { reason = (await response.json()).error; } catch { /* no reason given */ }
        throw Object.assign(new Error('relay'), { reason });
      }
      const type = response.headers.get('Content-Type') || '';
      if (/^video\//i.test(type)) return await readVideo(mine, type, response.body.getReader(), heard, controller);
      use('camera');
      const stream = /^multipart\//i.test(type);
      const frames = stream ? frameReader(type) : null;
      const chunks = [];
      const reader = response.body.getReader();
      for (;;) {
        const { done, value } = await reader.read();
        if (mine !== session) return;
        if (done) break;
        heard();
        if (!stream) chunks.push(value);
        else for (const image of frames(value)) showFrame(image);
      }
      if (stream) throw new Error('ended');
      showFrame(new Blob(chunks, { type }));
    } finally {
      clearTimeout(silence);
      controller.abort();  // also frees the robot's connection after an error here
    }
  }

  // Hands a live MP4 to the browser as it comes. Throws like readImages().
  async function readVideo(mine, type, reader, heard, controller) {
    if (!LiveVideo.supported(type)) throw Object.assign(new Error('codec'), { reason: 'video_unsupported' });
    use('camera-video');
    video = LiveVideo.open(el('camera-video'), type, {
      shown: (width, height) => { if (mine === session) showing(width, height); },
      blocked: yes => { if (mine === session && yes) fail(I18n.t('camera.tap')); },
      failed: () => controller.abort(),
    });
    for (;;) {
      const { done, value } = await reader.read();
      if (mine !== session) return;
      if (done) throw new Error('ended');
      heard();
      video.push(value);
    }
  }

  // Cuts an MJPEG stream into images: returns a function that takes the next
  // bytes and gives the images they complete. Uses each part's Content-Length,
  // or the next boundary for the cameras that send none.
  function frameReader(type) {
    // Some cameras count the leading dashes in the boundary, some don't.
    const name = (/boundary="?([^";]+)/i.exec(type) || ['', ''])[1].trim().replace(/^-+/, '');
    const bytesOf = text => Uint8Array.from(text, c => c.charCodeAt(0));
    const HEAD_END = bytesOf('\r\n\r\n');
    const BOUNDARY = bytesOf(`\r\n--${name}`);
    let buffer = new Uint8Array(64 * 1024);
    let length = 0;
    let body = -1;   // where the image starts, -1 while reading the part's headers
    let size = -1;   // its Content-Length, -1 when not given
    let looked = 0;  // no boundary before this

    const find = (pattern, from) => {
      for (let i = buffer.indexOf(pattern[0], from); i >= 0 && i + pattern.length <= length; i = buffer.indexOf(pattern[0], i + 1)) {
        if (pattern.every((byte, k) => buffer[i + k] === byte)) return i;
      }
      return -1;
    };
    const consume = n => {
      buffer.copyWithin(0, n, length);
      length -= n;
      looked = 0;
    };

    return chunk => {
      const images = [];
      if (length + chunk.length > MAX_FRAME_BYTES) throw new Error('not a stream');
      if (length + chunk.length > buffer.length) {
        const bigger = new Uint8Array(Math.max(2 * buffer.length, length + chunk.length));
        bigger.set(buffer.subarray(0, length));
        buffer = bigger;
      }
      buffer.set(chunk, length);
      length += chunk.length;
      for (;;) {
        if (body < 0) {
          const end = find(HEAD_END, looked);
          if (end < 0) {
            looked = Math.max(0, length - HEAD_END.length);
            return images;
          }
          const head = String.fromCharCode(...buffer.subarray(Math.max(0, end - 1024), end));
          size = Number((/content-length:\s*(\d+)/i.exec(head) || [0, -1])[1]);
          consume(end + HEAD_END.length);
          body = 0;
        }
        let end = size;
        if (size < 0) {
          end = find(BOUNDARY, looked);
          if (end < 0) {
            looked = Math.max(0, length - BOUNDARY.length);
            return images;
          }
        } else if (length < size) {
          return images;
        }
        if (end > 0) images.push(new Blob([buffer.slice(0, end)], { type: 'image/jpeg' }));
        consume(end);
        body = -1;
      }
    };
  }

  // One image is decoded at a time; of those arriving meanwhile, only the
  // newest is kept, so a slow phone skips images instead of falling behind.
  function showFrame(image) {
    if (frameUrl) {
      nextFrame = image;
      return;
    }
    frameUrl = URL.createObjectURL(image);
    el('camera').src = frameUrl;
  }

  function frameDone() {
    if (frameUrl) URL.revokeObjectURL(frameUrl);
    frameUrl = '';
    const image = nextFrame;
    nextFrame = null;
    if (image) showFrame(image);
  }

  // --- The image on the page ----------------------------------------------------

  // A new image is on the page.
  function showing(width, height) {
    fresh = Date.now();
    failures = 0;
    seen = true;
    el('camera-error').hidden = true;
    markFailed(false);
    // The stage takes the camera's shape (16:9 until the first image).
    if (width && height) {
      const ratio = `${width} / ${height}`;
      const style = el('stage').style;
      if (style.getPropertyValue('--camera-ratio') !== ratio) style.setProperty('--camera-ratio', ratio);
    }
  }

  function onLoad() {
    const image = el('camera');
    if (!running || !image.getAttribute('src')) return;
    showing(image.naturalWidth, image.naturalHeight);
    if (config.relayed) frameDone();
    else if (config.mode === 'snapshot') later(loadDirect, SNAPSHOT_MS);
  }

  function onError() {
    if (!running || !el('camera').getAttribute('src')) return;
    if (config.relayed) return frameDone();  // one damaged image: watch() speaks up if they all are
    fail();
    // The camera may come back: keep trying.
    later(loadDirect, config.mode === 'snapshot' ? SNAPSHOT_MS : RETRY_MS);
  }

  // The rotate button (phones only, camera on): upright, it switches to the
  // full-screen landscape view; sideways, back to upright. Locking the
  // orientation needs full screen and isn't offered everywhere (iOS Safari):
  // then a short hint asks to turn the phone. Turned by hand, there is nothing
  // to go back from: no button.
  const phone = window.matchMedia('(pointer: coarse)');
  const landscape = window.matchMedia('(orientation: landscape)');
  let hintTimer = null;

  function renderRotate() {
    const button = el('camera-rotate');
    button.hidden = !(phone.matches && document.body.classList.contains('camera-on')
      && (!landscape.matches || document.fullscreenElement));
    const label = I18n.t(landscape.matches ? 'camera.rotate.portrait' : 'camera.rotate.landscape');
    button.setAttribute('aria-label', label);
    button.title = label;
    button.classList.toggle('to-portrait', landscape.matches);
  }

  function showRotateHint() {
    const hint = el('camera-rotate-hint');
    hint.hidden = false;
    clearTimeout(hintTimer);
    hintTimer = setTimeout(() => { hint.hidden = true; }, 3000);
  }

  async function rotate() {
    const orientation = screen.orientation;
    if (landscape.matches) {
      try { if (orientation && orientation.unlock) orientation.unlock(); } catch { /* not locked */ }
      if (document.fullscreenElement) {
        try { await document.exitFullscreen(); } catch { /* already out */ }
      }
      return;
    }
    try {
      if (!document.fullscreenElement && document.documentElement.requestFullscreen) {
        await document.documentElement.requestFullscreen({ navigationUI: 'hide' });
      }
      await orientation.lock('landscape');
    } catch {
      if (document.fullscreenElement) {
        try { await document.exitFullscreen(); } catch { /* already out */ }
      }
      showRotateHint();
    }
  }

  function render() {
    const set = !!config.address;
    const shown = set && !hiddenByOwner();
    document.body.classList.toggle('has-camera', set);
    document.body.classList.toggle('camera-on', shown);
    el('camera-toggle').hidden = !set;
    el('camera-toggle').textContent = I18n.t(shown ? 'camera.hide' : 'camera.show');
    if (shown && !running) start();
    if (!shown && running) stop();
    renderRotate();
  }

  async function init() {
    el('camera').alt = I18n.t('camera.alt');
    el('camera-video').setAttribute('aria-label', I18n.t('camera.alt'));
    el('camera').addEventListener('load', onLoad);
    el('camera').addEventListener('error', onError);
    el('camera-rotate').addEventListener('click', rotate);
    landscape.addEventListener('change', renderRotate);
    phone.addEventListener('change', renderRotate);
    // Leaving full screen (back gesture) lets the phone turn freely again.
    document.addEventListener('fullscreenchange', () => {
      if (!document.fullscreenElement) {
        try { if (screen.orientation && screen.orientation.unlock) screen.orientation.unlock(); } catch { /* not locked */ }
      }
      renderRotate();
    });
    el('camera-toggle').addEventListener('click', () => {
      remember(document.body.classList.contains('camera-on'));
      render();
    });
    // No image is loaded for a hidden page; it comes back with the page.
    document.addEventListener('visibilitychange', () => {
      if (!running) return;
      if (document.hidden) halt();
      else start();
    });
    window.addEventListener('pagehide', () => { if (running) halt(); });
    try {
      const response = await fetch('/api/camera');
      if (response.ok) config = await response.json();
    } catch { /* offline or older firmware: no camera */ }
    render();
  }

  return { init, reconnected };
})();
