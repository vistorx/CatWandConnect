// Remote access setup wizard: the Tailscale account, the auth key, the phone
// app, then the robot's remote address with its QR code. Drives
// GET/🔒PUT /api/remote-access (docs/api.md); the open step is in the URL
// hash, so the main screen's banner can link to a step (remote.html#key).
const $ = id => document.getElementById(id);

const STEPS = ['account', 'key', 'paste', 'connect', 'app', 'done'];
const LINKS = {
  signup: 'https://login.tailscale.com/start',
  keys: 'https://login.tailscale.com/admin/settings/keys',
  machines: 'https://login.tailscale.com/admin/machines',
  appStore: 'https://apps.apple.com/app/tailscale/id1470499037',
  googlePlay: 'https://play.google.com/store/apps/details?id=com.tailscale.ipn',
};
const POLL_MS = 2000;
// The parts list's board advice, in the page's language.
const WHICH_BOARD = {
  en: 'https://vistorx.github.io/CatWandConnect/bom/#which-board',
  fr: 'https://vistorx.github.io/CatWandConnect/fr/bom/#quelle-carte-',
};

let step = null;
let remote = null;  // the last GET /api/remote-access
let poll = null;

const connected = () => !!remote && remote.state.startsWith('connected');
const address = () => (remote && remote.address ? `http://${remote.address}/` : '');
// This page was opened at the robot's remote address.
const viaRemote = () => remote?.viaRemoteAccess === true || HomeScreen.onTailnet();
const escape = text => String(text).replace(/[&<>"]/g, c => `&#${c.charCodeAt(0)};`);
const external = (href, key, kind = 'secondary') =>
  `<a href="${href}" class="button-link ${kind}" target="_blank" rel="noopener">${I18n.t(key)}</a>`;

async function load() {
  try {
    remote = (await Api.call('GET', '/api/remote-access')).data;
  } catch { /* offline: keep the last known state */ }
  return remote;
}

function say(kind, text) {
  $('message').dataset.kind = kind;
  $('message').textContent = text;
}

function go(next) {
  say('', '');
  if (remote?.state === 'unsupported') return unsupported();
  show(next);
}

// A board without PSRAM can't run remote access: no steps, just why.
function unsupported() {
  step = null;
  clearInterval(poll);
  poll = null;
  if (location.hash) history.replaceState(null, '', location.pathname);
  $('progress').textContent = '';
  $('step-title').textContent = I18n.t('remote.title');
  $('step-text').textContent = I18n.t('remote.unsupported');
  $('body').innerHTML = external(WHICH_BOARD[document.documentElement.lang] || WHICH_BOARD.en, 'remote.wizard.unsupported.link');
  $('primary').hidden = false;
  $('primary').disabled = false;
  $('primary').textContent = I18n.t('remote.wizard.unsupported.back');
  $('primary').onclick = () => { location.href = 'settings.html#network'; };
  $('secondary').hidden = true;
}

// --- Steps ------------------------------------------------------------------

function show(next) {
  step = STEPS.includes(next) ? next : STEPS[0];
  if (location.hash.slice(1) !== step) history.replaceState(null, '', `#${step}`);
  clearInterval(poll);
  poll = null;
  const n = STEPS.indexOf(step);
  $('progress').textContent = I18n.t('calibration.progress', { n: n + 1, total: STEPS.length });
  $('step-title').textContent = I18n.t(`remote.wizard.${step}.title`);
  $('step-text').textContent = I18n.t(`remote.wizard.${step}.text`);

  const primary = $('primary');
  const secondary = $('secondary');
  primary.hidden = false;
  primary.disabled = false;
  primary.textContent = I18n.t('remote.wizard.next');
  primary.onclick = () => go(STEPS[n + 1]);
  secondary.hidden = n === 0;
  secondary.textContent = I18n.t('nav.back');
  secondary.onclick = () => go(STEPS[n - 1]);
  RENDER[step]();
  window.scrollTo(0, 0);
}

const RENDER = {
  account() {
    $('body').innerHTML = `
      ${external(LINKS.signup, 'remote.wizard.account.link')}
      <p class="hint">${I18n.t('remote.wizard.account.have')}</p>`;
  },

  key() {
    $('body').innerHTML = `
      ${external(LINKS.keys, 'remote.wizard.key.link')}
      <ol class="wizard-list">
        ${['1', '2', '3', '4', '5'].map(i => `<li>${I18n.t(`remote.wizard.key.${i}`)}</li>`).join('')}
      </ol>`;
  },

  paste() {
    $('body').innerHTML = `
      <fieldset>
        <div class="field wide">
          <label for="key">${I18n.t('remote.key')}</label>
          <input id="key" type="password" autocomplete="off" autocapitalize="off" spellcheck="false" maxlength="120" placeholder="tskey-auth-…">
        </div>
      </fieldset>
      <p class="hint">${I18n.t('remote.wizard.paste.private')}</p>
      ${remote?.enabled ? `<p class="hint">${I18n.t('remote.wizard.paste.saved')}
        <button type="button" class="text-button" id="keep">${I18n.t('remote.wizard.paste.keep')}</button></p>` : ''}`;
    $('keep')?.addEventListener('click', () => go('connect'));
    const primary = $('primary');
    primary.textContent = I18n.t('remote.wizard.paste.connect');
    primary.onclick = connect;
    $('key').addEventListener('keydown', event => { if (event.key === 'Enter') connect(); });
    if (remote?.state === 'unsupported') {
      primary.disabled = true;
      say('error', I18n.t('remote.unsupported'));
    }
  },

  connect() {
    $('body').innerHTML = '<div class="note remote-state"><p><strong id="state"></strong></p><p id="state-help"></p></div><div id="expiry"></div>';
    renderState();
    poll = setInterval(async () => { await load(); renderState(); }, POLL_MS);
  },

  app() {
    $('body').innerHTML = `
      <div class="link-stack store-links">
        ${external(LINKS.appStore, 'remote.wizard.app.ios')}
        ${external(LINKS.googlePlay, 'remote.wizard.app.android')}
      </div>
      <ol class="wizard-list">
        ${['1', '2', '3'].map(i => `<li>${I18n.t(`remote.wizard.app.${i}`)}</li>`).join('')}
      </ol>`;
  },

  done() {
    const primary = $('primary');
    primary.textContent = I18n.t('remote.wizard.done.button');
    primary.onclick = () => { location.href = 'settings.html#network'; };
    if (!connected()) {
      $('body').innerHTML = `<p class="note">${I18n.t('remote.wizard.done.not_connected', { state: I18n.t(`remote.state.${remote?.state || 'off'}`) })}</p>`;
      return;
    }
    const url = address();
    const here = location.hostname === remote.address;
    $('body').innerHTML = `
      <p class="remote-address"><output>${escape(url)}</output></p>
      <div class="qr">${qrSvg(url)}</div>
      ${here ? '' : `<a href="${escape(url)}" class="button-link secondary" id="open">${I18n.t('remote.wizard.done.open')}</a>`}
      <p class="hint">${I18n.t(here ? 'remote.wizard.done.here' : viaRemote() ? 'remote.wizard.done.via' : 'remote.wizard.done.hint')}</p>
      ${viaRemote() ? `<button type="button" class="secondary" id="home-screen">${I18n.t('help.home')}</button>` : ''}
      <div id="expiry"></div>`;
    $('home-screen')?.addEventListener('click', () => HomeScreen.open());
    renderExpiry();
  },
};

// The key goes to the robot; the robot answers at once with `connecting`.
async function connect() {
  const key = $('key').value.trim();
  const body = { enabled: true };
  if (key) body.key = key;
  $('primary').disabled = true;
  const { ok, data } = await Api.call('PUT', '/api/remote-access', body);
  $('primary').disabled = false;
  if (data.error === 'pin_required') return;
  if (!ok) {
    say('error', I18n.t(`error.${data.error || 'invalid_request'}`));
    $('key').focus();
    return;
  }
  remote = data;
  go('connect');
}

// --- Waiting for connected ----------------------------------------------------

function renderState() {
  if (step !== 'connect' || !remote) return;
  const state = remote.state;
  $('state').textContent = I18n.t(`remote.state.${state}`);
  $('state-help').innerHTML = I18n.t(`remote.wizard.connect.${state}`, { report: `<a href="info.html">${I18n.t('nav.info')}</a>` });
  $('primary').disabled = !connected();
  $('primary').textContent = I18n.t('remote.wizard.next');
  $('primary').onclick = () => go('app');
  // A refused key: back to a new key.
  if (state === 'key_expired' || state === 'off') {
    $('primary').disabled = false;
    $('primary').textContent = I18n.t(state === 'off' ? 'remote.wizard.connect.paste' : 'remote.wizard.connect.new_key');
    $('primary').onclick = () => go(state === 'off' ? 'paste' : 'key');
  }
  renderExpiry();
}

// The robot's key expires unless its expiry is turned off on Tailscale.
function renderExpiry() {
  const box = $('expiry');
  if (!box) return;
  if (!connected() || !remote.keyExpiry) {
    box.innerHTML = '';
    return;
  }
  const date = new Date(remote.keyExpiry * 1000).toLocaleDateString(document.documentElement.lang);
  box.innerHTML = `<div class="note"><p>${I18n.t('remote.wizard.expiry', { date, name: `<b>${escape(remote.deviceName || '')}</b>` })}</p>
    ${external(LINKS.machines, 'remote.wizard.expiry.link')}</div>`;
}

// --- QR code, drawn here (qrcode.js), no outside service ---------------------------

function qrSvg(text) {
  const qr = qrcode(0, 'M');
  qr.addData(text);
  qr.make();
  const size = qr.getModuleCount();
  const quiet = 4;  // white border the scanners need
  let path = '';
  for (let row = 0; row < size; row++) {
    for (let col = 0; col < size; col++) {
      if (qr.isDark(row, col)) path += `M${col + quiet} ${row + quiet}h1v1h-1z`;
    }
  }
  const box = size + 2 * quiet;
  return `<svg viewBox="0 0 ${box} ${box}" role="img" aria-label="${escape(I18n.t('remote.wizard.done.qr', { address: text }))}" shape-rendering="crispEdges">
    <rect width="${box}" height="${box}" fill="#fff"/><path d="${path}" fill="#000"/></svg>`;
}

window.addEventListener('hashchange', () => {
  const asked = location.hash.slice(1);
  if (asked && asked !== step) go(asked);
});

I18n.load().then(async () => {
  await load();
  if (remote?.state === 'unsupported') return unsupported();
  // Already connected and no step asked: straight to the address.
  const asked = location.hash.slice(1);
  show(STEPS.includes(asked) ? asked : connected() ? 'done' : STEPS[0]);
});
