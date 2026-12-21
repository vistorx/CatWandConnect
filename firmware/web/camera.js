// Camera on the main screen: the image of an IP camera behind the joystick
// (GET /api/camera, docs/camera.md). When the robot relays it (`relayed`),
// the page loads it from the robot (/api/camera/stream, a relative address,
// so it works at home and through Remote access alike); otherwise straight
// from the camera's address. An MJPEG stream is shown as is, a JPEG snapshot
// is fetched again about every second. Whether the image shows is remembered
// per phone.
const Camera = (() => {
  const STORAGE_KEY = 'cwc.camera';  // 'hidden': joystick only
  const SNAPSHOT_MS = 1000;

  const RELAY_URL = '/api/camera/stream';

  let config = { address: '', mode: 'stream', relayed: false };
  let diagnosed = false;  // why a relayed image failed, asked once per start
  let errorText = '';     // the robot's reason, kept while the image fails
  let snapshotTimer = null;
  let running = false;

  const el = id => document.getElementById(id);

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

  const imageUrl = () => (config.relayed ? RELAY_URL : config.address);

  // The snapshot again, past the browser's cache.
  function snapshotUrl() {
    const base = imageUrl();
    const separator = base.includes('?') ? '&' : '?';
    return `${base}${separator}_=${Date.now()}`;
  }

  function nextSnapshot() {
    clearTimeout(snapshotTimer);
    if (!running || config.mode !== 'snapshot') return;
    snapshotTimer = setTimeout(() => {
      if (running && !document.hidden) el('camera').src = snapshotUrl();
      else nextSnapshot();
    }, SNAPSHOT_MS);
  }

  function start() {
    const image = el('camera');
    running = true;
    clearTimeout(snapshotTimer);
    el('camera-error').hidden = true;
    diagnosed = false;
    errorText = '';
    image.hidden = false;
    image.src = config.mode === 'snapshot' ? snapshotUrl() : imageUrl();
  }

  // Drops the image, which also closes an MJPEG stream: some cameras serve
  // only one at a time.
  function stop() {
    running = false;
    clearTimeout(snapshotTimer);
    const image = el('camera');
    image.removeAttribute('src');
    image.hidden = true;
    el('camera-error').hidden = true;
  }

  // The rotate button (phones only, camera on): upright, it switches to the
  // full-screen landscape view; sideways, back to upright. Locking the
  // orientation needs full screen and isn't offered everywhere (iOS Safari):
  // then a short hint asks to turn the phone.
  const phone = window.matchMedia('(pointer: coarse)');
  const landscape = window.matchMedia('(orientation: landscape)');
  let hintTimer = null;

  function renderRotate() {
    const button = el('camera-rotate');
    button.hidden = !(phone.matches && document.body.classList.contains('camera-on'));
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
    el('camera-toggle').setAttribute('aria-pressed', String(shown));
    if (shown && !running) start();
    if (!shown && running) stop();
    renderRotate();
  }

  function onLoad() {
    const image = el('camera');
    el('camera-error').hidden = true;
    image.classList.remove('failed');
    diagnosed = false;
    errorText = '';
    // The stage takes the camera's shape (16:9 until the first image).
    if (image.naturalWidth && image.naturalHeight) {
      el('stage').style.setProperty('--camera-ratio', `${image.naturalWidth} / ${image.naturalHeight}`);
    }
    nextSnapshot();
  }

  // The robot says why it couldn't relay the image (wrong login, camera off,
  // too many phones). Reading only the status closes the relay at once.
  async function diagnose() {
    if (diagnosed || !config.relayed) return;
    diagnosed = true;
    const controller = new AbortController();
    try {
      const response = await fetch(`${RELAY_URL}?_=${Date.now()}`, { signal: controller.signal, cache: 'no-store' });
      if (response.ok) return controller.abort();
      const { error } = await response.json();
      const key = `camera.error.${error}`;
      if (I18n.t(key) !== key) {
        errorText = I18n.t(key);
        el('camera-error-text').textContent = errorText;
      }
    } catch { /* offline: keep the general message */ }
  }

  function onError() {
    if (!running || !el('camera').getAttribute('src')) return;
    el('camera').classList.add('failed');  // no broken-image icon
    el('camera-error-text').textContent = errorText || I18n.t('camera.error');
    el('camera-error').hidden = false;
    diagnose();
    // A snapshot camera may come back: keep trying at the same pace.
    nextSnapshot();
  }

  async function init() {
    el('camera').alt = I18n.t('camera.alt');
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
    });
    el('camera-toggle').addEventListener('click', () => {
      remember(document.body.classList.contains('camera-on'));
      render();
    });
    // A stream reconnects when the page comes back to the front.
    document.addEventListener('visibilitychange', () => {
      if (!running) return;
      if (document.hidden && config.mode === 'stream') {
        el('camera').removeAttribute('src');
      } else if (!document.hidden) {
        start();
      }
    });
    try {
      const response = await fetch('/api/camera');
      if (response.ok) config = await response.json();
    } catch { /* offline or older firmware: no camera */ }
    render();
  }

  return { init };
})();
