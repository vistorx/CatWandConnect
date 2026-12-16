// Camera on the main screen: the image of an IP camera behind the joystick
// (GET /api/camera, docs/camera.md). The browser loads it straight from the
// camera; the robot only keeps the address. An MJPEG stream is shown as is, a
// JPEG snapshot is fetched again about every second. Whether the image shows
// is remembered per phone.
const Camera = (() => {
  const STORAGE_KEY = 'cwc.camera';  // 'hidden': joystick only
  const SNAPSHOT_MS = 1000;

  let config = { address: '', mode: 'stream' };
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

  // The snapshot again, past the browser's cache.
  function snapshotUrl() {
    const separator = config.address.includes('?') ? '&' : '?';
    return `${config.address}${separator}_=${Date.now()}`;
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
    image.hidden = false;
    image.src = config.mode === 'snapshot' ? snapshotUrl() : config.address;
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
  }

  function onLoad() {
    const image = el('camera');
    el('camera-error').hidden = true;
    image.classList.remove('failed');
    // The stage takes the camera's shape (16:9 until the first image).
    if (image.naturalWidth && image.naturalHeight) {
      el('stage').style.setProperty('--camera-ratio', `${image.naturalWidth} / ${image.naturalHeight}`);
    }
    nextSnapshot();
  }

  function onError() {
    if (!running || !el('camera').getAttribute('src')) return;
    el('camera').classList.add('failed');  // no broken-image icon
    el('camera-error').hidden = false;
    // A snapshot camera may come back: keep trying at the same pace.
    nextSnapshot();
  }

  async function init() {
    el('camera').alt = I18n.t('camera.alt');
    el('camera').addEventListener('load', onLoad);
    el('camera').addEventListener('error', onError);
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
