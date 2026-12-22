// Remote access setup wizard: the service (Tailscale, NetBird or WireGuard), its
// account, the key, the phone app, then the robot's remote address with its
// QR code. Drives GET/🔒PUT /api/remote-access (docs/api.md); the open step
// is in the URL hash, so the main screen's banner can link to a step
// (remote.html#key).
const $ = id => document.getElementById(id);

const STEPS = ['provider', 'account', 'key', 'paste', 'connect', 'app', 'done'];
const LINKS = {
  tailscale: {
    signup: 'https://login.tailscale.com/start',
    keys: 'https://login.tailscale.com/admin/settings/keys',
    machines: 'https://login.tailscale.com/admin/machines',
    appStore: 'https://apps.apple.com/app/tailscale/id1470499037',
    googlePlay: 'https://play.google.com/store/apps/details?id=com.tailscale.ipn',
  },
  netbird: {
    signup: 'https://app.netbird.io/',
    keys: 'https://app.netbird.io/setup-keys',
    appStore: 'https://apps.apple.com/app/netbird-p2p-vpn/id6469329339',
    googlePlay: 'https://play.google.com/store/apps/details?id=io.netbird.client',
  },
  // The owner's own server: no account and no keys page.
  wireguard: {
    appStore: 'https://apps.apple.com/app/wireguard/id1441195209',
    googlePlay: 'https://play.google.com/store/apps/details?id=com.wireguard.android',
  },
};
const KEY_PLACEHOLDER = { tailscale: 'tskey-auth-…', netbird: 'XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX' };
const CONFIG_PLACEHOLDER = '[Interface]\nPrivateKey = …\nAddress = 10.8.0.5/24\n\n[Peer]\nPublicKey = …\nAllowedIPs = 10.8.0.0/24\nEndpoint = vpn.example.com:51820';
const NETBIRD_CLOUD = 'https://api.netbird.io';
const PROVIDER_KEY = 'cwc.remote-provider';  // the service picked in step 1, until Connect saves it
const POLL_MS = 2000;
// The parts list's board advice, in the page's language.
const WHICH_BOARD = {
  en: 'https://vistorx.github.io/CatWandConnect/bom/#which-board',
  fr: 'https://vistorx.github.io/CatWandConnect/fr/bom/#quelle-carte-',
};

let step = null;
let remote = null;  // the last GET /api/remote-access
let poll = null;
let shown = null;   // what step 5's state box says

// The service this setup is for: picked in step 1, else the robot's. Once
// connecting, the steps are about the one the robot uses.
function provider() {
  if (['connect', 'app', 'done'].includes(step)) return remote?.provider || 'tailscale';
  let picked = null;
  try { picked = sessionStorage.getItem(PROVIDER_KEY); } catch { /* private browsing */ }
  const ids = (remote?.providers || []).filter(p => p.available).map(p => p.id);
  if (picked && ids.includes(picked)) return picked;
  return remote?.provider || 'tailscale';
}
function pick(id) {
  try { sessionStorage.setItem(PROVIDER_KEY, id); } catch { /* private browsing */ }
}
function unpick() {
  try { sessionStorage.removeItem(PROVIDER_KEY); } catch { /* private browsing */ }
}
const links = () => LINKS[provider()] || LINKS.tailscale;
// The wizard's text for this service: NetBird has its own where it differs.
function tk(name) {
  const own = `remote.wizard.${provider()}.${name}`;
  return I18n.t(own) !== own ? own : `remote.wizard.${name}`;
}
const tt = (name, vars) => I18n.t(tk(name), vars);

// Tailscale with the owner's own Headscale server.
const headscale = () => provider() === 'tailscale' && remote?.provider === 'tailscale' && !!remote.managementUrl;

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
  const first = step === null;
  step = STEPS.includes(next) ? next : STEPS[0];
  if (location.hash.slice(1) !== step) history.replaceState(null, '', `#${step}`);
  clearInterval(poll);
  poll = null;
  const n = STEPS.indexOf(step);
  $('progress').textContent = I18n.t('calibration.progress', { n: n + 1, total: STEPS.length });
  $('step-title').textContent = tt(`${step}.title`);
  $('step-text').textContent = tt(`${step}.text`);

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
  // The button that was tapped now belongs to the next step: screen readers
  // go on from its title.
  if (!first) $('step-title').focus();
  window.scrollTo(0, 0);
}

const RENDER = {
  // One service at a time; all need PSRAM, so all are offered or none.
  provider() {
    const ids = (remote?.providers || [{ id: 'tailscale', available: true }]).filter(p => p.available).map(p => p.id);
    const chosen = provider();
    $('body').innerHTML = `
      <fieldset class="choices" aria-labelledby="step-title">
        ${ids.map(id => `<label class="choice"><input type="radio" name="provider" value="${id}"${id === chosen ? ' checked' : ''}>
          <span>${I18n.t(`remote.wizard.provider.${id}`)}</span></label>`).join('')}
      </fieldset>`;
    document.querySelectorAll('input[name=provider]').forEach(input => input.addEventListener('change', () => pick(input.value)));
    $('primary').onclick = () => {
      pick(document.querySelector('input[name=provider]:checked')?.value || chosen);
      go('account');
    };
  },

  account() {
    $('body').innerHTML = `
      ${links().signup ? external(links().signup, tk('account.link')) : ''}
      <p class="hint">${tt('account.have')}</p>`;
  },

  key() {
    $('body').innerHTML = `
      ${links().keys ? external(links().keys, tk('key.link')) : ''}
      <ol class="wizard-list">
        ${['1', '2', '3', '4', '5'].map(i => `<li>${tt(`key.${i}`)}</li>`).join('')}
      </ol>
      <p class="hint">${tt('key.self')}</p>`;
  },

  paste() {
    const netbird = provider() === 'netbird';
    const wireguard = provider() === 'wireguard';
    const same = remote?.enabled && remote.provider === provider();
    const server = netbird && remote?.provider === 'netbird' && remote.managementUrl !== NETBIRD_CLOUD ? remote.managementUrl || '' : '';
    $('body').innerHTML = `
      <fieldset>
        ${wireguard ? `<div class="stacked">
          <label for="key">${I18n.t('remote.key.wireguard')}</label>
          <textarea id="key" rows="9" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false" placeholder="${escape(CONFIG_PLACEHOLDER)}"></textarea>
        </div>` : `<div class="field wide">
          <label for="key">${I18n.t(netbird ? 'remote.key.netbird' : 'remote.key')}</label>
          <input id="key" type="password" autocomplete="off" autocapitalize="off" spellcheck="false" maxlength="120" placeholder="${KEY_PLACEHOLDER[provider()] || ''}">
        </div>`}
        ${wireguard ? '' : netbird ? `<div class="field wide">
          <label for="server">${I18n.t('remote.wizard.paste.server')}</label>
          <input id="server" type="url" autocomplete="off" autocapitalize="off" spellcheck="false" maxlength="127" placeholder="${NETBIRD_CLOUD}" value="${escape(server)}">
        </div>
        <p class="hint">${I18n.t('remote.wizard.paste.server_hint')}</p>` : `<details class="advanced"${headscale() ? ' open' : ''}>
          <summary>${I18n.t('remote.headscale')}</summary>
          <div class="field wide">
            <label for="server">${I18n.t('remote.headscale.url')}</label>
            <input id="server" type="url" autocomplete="off" autocapitalize="off" spellcheck="false" maxlength="127" placeholder="https://headscale.example.com" value="${escape(headscale() ? remote.managementUrl : '')}">
          </div>
          <p class="hint">${I18n.t('remote.headscale.hint')}</p>
        </details>`}
      </fieldset>
      <p class="hint">${I18n.t('remote.wizard.paste.private')}</p>
      ${same ? `<p class="hint">${tt('paste.saved')}
        <button type="button" class="text-button" id="keep">${tt('paste.keep')}</button></p>` : ''}`;
    $('keep')?.addEventListener('click', () => go('connect'));
    const primary = $('primary');
    primary.textContent = I18n.t('remote.wizard.paste.connect');
    primary.onclick = connect;
    $('key').addEventListener('keydown', event => { if (event.key === 'Enter' && !wireguard) connect(); });
    if (remote?.state === 'unsupported') {
      primary.disabled = true;
      say('error', I18n.t('remote.unsupported'));
    }
  },

  connect() {
    $('body').innerHTML = '<div class="note remote-state" role="status"><p><strong id="state"></strong></p><p id="state-help"></p><p id="state-problem" hidden></p></div><div id="expiry"></div>';
    shown = null;
    renderState();
    poll = setInterval(async () => { await load(); renderState(); }, POLL_MS);
  },

  app() {
    $('body').innerHTML = `
      <div class="link-stack store-links">
        ${external(links().appStore, tk('app.ios'))}
        ${external(links().googlePlay, tk('app.android'))}
      </div>
      <ol class="wizard-list">
        ${['1', '2', '3'].map(i => `<li>${tt(`app.${i}`)}</li>`).join('')}
      </ol>
      ${headscale() ? `<p class="hint">${I18n.t('remote.wizard.app.headscale')}</p>` : ''}`;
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

// An error in the chosen service's words when it has its own (error.invalid_key.netbird).
function errorText(error) {
  const service = provider() === 'tailscale' && $('server')?.value.trim() ? 'headscale' : provider();
  const own = `error.${error}.${service}`;
  return I18n.t(I18n.t(own) !== own ? own : `error.${error}`);
}

// The key goes to the robot; the robot answers at once with `connecting`.
async function connect() {
  const key = $('key').value.trim();
  const body = { enabled: true, provider: provider() };
  if (key) body.key = key;
  if ($('server')) body.managementUrl = $('server').value.trim();
  // The robot leaves the network this page was opened through.
  if (remote?.viaRemoteAccess && (key || body.provider !== remote.provider) && !window.confirm(I18n.t('remote.leave_confirm'))) return;
  $('primary').disabled = true;
  say('', '');
  let answer;
  try {
    answer = await Api.call('PUT', '/api/remote-access', body);
  } catch {
    say('error', I18n.t('link.offline'));
    return;
  } finally {
    $('primary').disabled = false;
  }
  const { ok, data } = answer;
  if (data.error === 'pin_required') return;
  if (!ok) {
    say('error', errorText(data.error || 'invalid_request'));
    ((/url/.test(data.error) && $('server')) || $('key')).focus();
    return;
  }
  remote = data;
  unpick();
  go('connect');
}

// --- Waiting for connected ----------------------------------------------------

function renderState() {
  if (step !== 'connect' || !remote) return;
  const state = remote.state;
  // Only what changed: the box is read aloud each time it is written.
  const problem = remote.problem ? I18n.t(`remote.problem.${remote.problem}`) : '';
  if (shown !== state + problem) {
    shown = state + problem;
    $('state').textContent = I18n.t(`remote.state.${state}`);
    $('state-help').innerHTML = tt(`connect.${state}`, { report: `<a href="info.html">${I18n.t('nav.info')}</a>` });
    $('state-problem').hidden = !problem;
    $('state-problem').textContent = problem;
  }
  $('primary').disabled = !connected();
  $('primary').textContent = I18n.t('remote.wizard.next');
  $('primary').onclick = () => go('app');
  // A refused key: back to a new key.
  if (state === 'key_expired' || state === 'off') {
    $('primary').disabled = false;
    $('primary').textContent = I18n.t(state === 'off' ? 'remote.wizard.connect.paste' : 'remote.wizard.connect.new_key');
    $('primary').onclick = () => {
      unpick();  // a key for the robot's service, not one picked and left
      go(state === 'off' ? 'paste' : 'key');
    };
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
  box.innerHTML = `<div class="note"><p>${I18n.t(headscale() ? 'remote.wizard.expiry.headscale' : 'remote.wizard.expiry', { date, name: `<b>${escape(remote.deviceName || '')}</b>` })}</p>
    ${headscale() ? '' : external(LINKS.tailscale.machines, 'remote.wizard.expiry.link')}</div>`;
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