// Settings page: reads and writes /api/settings (docs/api.md).
const $ = id => document.getElementById(id);
const AXES = ['horizontal', 'vertical'];

// One fieldset per Axis, built from a list of fields.
function axisFields(container, fields) {
  for (const axis of AXES) {
    const set = document.createElement('fieldset');
    set.innerHTML = `<legend data-i18n="axis.${axis}"></legend>` + fields.map(f => `
      <div class="field">
        <label for="${axis}-${f.key}"><span data-i18n="settings.${f.key}"></span>
          <span class="unit">${f.unit}</span></label>
        <input id="${axis}-${f.key}" type="number" inputmode="decimal" step="${f.step}" min="${f.min}" max="${f.max}" required>
      </div>`).join('');
    container.append(set);
  }
}

function fill(settings, fields) {
  for (const axis of AXES) {
    for (const f of fields) $(`${axis}-${f.key}`).value = settings.axes[axis][f.key];
  }
}

function collect(fields) {
  const axes = {};
  for (const axis of AXES) {
    axes[axis] = {};
    for (const f of fields) axes[axis][f.key] = Number($(`${axis}-${f.key}`).value);
  }
  return { axes };
}

function report(form, kind, text) {
  const message = form.querySelector('.message');
  message.dataset.kind = kind;
  message.textContent = text;
}

async function save(form, body, fields) {
  const { ok, data: result } = await Api.call('PUT', '/api/settings', body);
  if (result.error === 'pin_required') return;
  if (!ok) {
    const axis = result.axis ? I18n.t(`axis.${result.axis}`) : '';
    report(form, 'error', I18n.t(`error.${result.error}`, { axis }));
    return;
  }
  fill(result, fields);
  report(form, 'ok', I18n.t('settings.saved'));
}

const MOTION = [
  { key: 'maxSpeed', unit: '°/s', step: 1, min: 10, max: 360 },
  { key: 'minSpeed', unit: '°/s', step: 1, min: 1, max: 359 },
  { key: 'maxAccel', unit: '°/s²', step: 10, min: 20, max: 2000 },
  { key: 'pauseMin', unit: 's', step: 0.1, min: 0, max: 60 },
  { key: 'pauseMax', unit: 's', step: 0.1, min: 0, max: 60 },
];

const LIMITS = [
  { key: 'min', unit: '°', step: 0.5, min: 0, max: 180 },
  { key: 'max', unit: '°', step: 0.5, min: 0, max: 180 },
  { key: 'stow', unit: '°', step: 0.5, min: 0, max: 180 },
];

// --- Wiring: GPIO, direction and pulse range, Stop button (/api/hardware) -------------------

// Factory pulse ranges, as in defaultHardware() (lib/robot_core/.../hardware.cpp).
const DEFAULT_PULSES = { horizontal: { min: 400, max: 2200 }, vertical: { min: 600, max: 2400 } };

function hardwareFields(hardware) {
  const options = hardware.allowedPins.map(pin => `<option value="${pin}">GPIO ${pin}</option>`).join('');
  $('hardware-axes').innerHTML = AXES.map(axis => `
    <fieldset>
      <legend>${I18n.t(`axis.${axis}`)}</legend>
      <div class="field">
        <label for="${axis}-pin">${I18n.t('settings.pin')}</label>
        <select id="${axis}-pin">${options}</select>
      </div>
      <div class="field">
        <label for="${axis}-inverted">${I18n.t('settings.inverted')}</label>
        <input id="${axis}-inverted" type="checkbox">
      </div>
      <details class="advanced">
        <summary>${I18n.t('settings.pulse.title')}</summary>
        <p class="hint">${I18n.t('settings.pulse.hint')}</p>
        <div class="field">
          <label for="${axis}-minPulse">${I18n.t('settings.minPulse')} <span class="unit">µs</span></label>
          <input id="${axis}-minPulse" type="number" step="10" min="300" max="2700" required>
        </div>
        <div class="field">
          <label for="${axis}-maxPulse">${I18n.t('settings.maxPulse')} <span class="unit">µs</span></label>
          <input id="${axis}-maxPulse" type="number" step="10" min="300" max="2700" required>
        </div>
        <p class="hint">
          ${I18n.t('settings.pulse.default', DEFAULT_PULSES[axis])}
          <button type="button" class="text-button" data-reset-pulse="${axis}">${I18n.t('settings.pulse.reset')}</button>
        </p>
      </details>
    </fieldset>`).join('') + `
    <fieldset>
      <legend>${I18n.t('settings.stop_button')}</legend>
      <p class="hint">${I18n.t('settings.stop_button.hint')}</p>
      <div class="field">
        <label for="stop-button-pin">${I18n.t('settings.stop_button.pin')}</label>
        <select id="stop-button-pin"><option value="">${I18n.t('settings.stop_button.none')}</option>${options}</select>
      </div>
    </fieldset>`;
  $('stop-button-pin').value = hardware.stopButtonPin ?? '';
  // A wrong value in a collapsed section must be visible to be fixed.
  $('hardware-axes').querySelectorAll('details input').forEach(input => {
    input.addEventListener('invalid', () => { input.closest('details').open = true; });
  });
  $('hardware-axes').querySelectorAll('[data-reset-pulse]').forEach(button => {
    button.addEventListener('click', () => {
      const axis = button.dataset.resetPulse;
      $(`${axis}-minPulse`).value = DEFAULT_PULSES[axis].min;
      $(`${axis}-maxPulse`).value = DEFAULT_PULSES[axis].max;
    });
  });
  for (const axis of AXES) {
    const a = hardware.axes[axis];
    $(`${axis}-pin`).value = a.pin;
    $(`${axis}-inverted`).checked = a.inverted;
    $(`${axis}-minPulse`).value = a.minPulse;
    $(`${axis}-maxPulse`).value = a.maxPulse;
  }
}

async function saveHardware(form) {
  const axes = {};
  for (const axis of AXES) {
    axes[axis] = {
      pin: Number($(`${axis}-pin`).value),
      inverted: $(`${axis}-inverted`).checked,
      minPulse: Number($(`${axis}-minPulse`).value),
      maxPulse: Number($(`${axis}-maxPulse`).value),
    };
  }
  const stopButton = $('stop-button-pin').value;
  const stopButtonPin = stopButton === '' ? null : Number(stopButton);
  const { ok, data: result } = await Api.call('PUT', '/api/hardware', { axes, stopButtonPin });
  if (result.error === 'pin_required') return;
  if (!ok) {
    report(form, 'error', I18n.t(`error.${result.error}`, { axis: result.axis ? I18n.t(`axis.${result.axis}`) : '' }));
    return;
  }
  report(form, 'ok', I18n.t(result.calibrationReset ? 'settings.restarting_recalibrate' : 'settings.restarting'));
  setTimeout(() => location.reload(), 8000);
}

// --- Camera: an IP camera's image on the main screen (/api/camera) ------------

// The robot never sends the camera's login back, only whether one is saved.
let cameraState = { address: '', mode: 'stream', relay: true, credentials: false, relayAvailable: false, rtspAvailable: false };

// "user:password@" typed in the address goes to the login fields: the robot
// keeps it apart and never shows it.
function moveLoginOutOfAddress() {
  const input = $('camera-address');
  const match = /^((?:https?|rtsp):\/\/)([^/?#@]*)@/i.exec(input.value.trim());
  if (!match) return;
  const [user, ...rest] = match[2].split(':');
  const decode = text => { try { return decodeURIComponent(text); } catch { return text; } };
  $('camera-user').value = decode(user);
  if (rest.length) $('camera-password').value = decode(rest.join(':'));
  input.value = match[1] + input.value.trim().slice(match[0].length);
}

// The saved login stays with its camera: the robot forgets it when the
// address's scheme, host or port changes (null while there is no whole address).
function cameraOrigin(address) {
  try {
    const url = new URL(address);
    // Browsers know no origin for rtsp://.
    return url.protocol === 'rtsp:' ? `rtsp://${url.hostname.toLowerCase()}:${url.port || 554}` : url.origin;
  } catch { return null; }
}

// The relay checkbox and the login follow the board and the address: no
// relay without PSRAM or for https://, and a login or rtsp:// always relays.
function renderCameraRelay() {
  const address = $('camera-address').value.trim();
  const https = /^https:/i.test(address);
  const rtsp = /^rtsp:/i.test(address);
  const moved = cameraState.credentials && !!address && cameraOrigin(address) !== cameraOrigin(cameraState.address);
  const kept = cameraState.credentials && !moved;
  $('camera-login-moved').hidden = !moved;
  $('camera-user').placeholder = $('camera-password').placeholder = kept ? I18n.t('camera.login_kept') : '';
  const login = kept || !!$('camera-user').value.trim();
  const canRelay = cameraState.relayAvailable && !https;
  $('camera-relay').disabled = !canRelay || login || rtsp;
  if (!canRelay) $('camera-relay').checked = false;
  else if (login || rtsp) $('camera-relay').checked = true;
  $('camera-mode').disabled = rtsp;  // always a stream
  if (rtsp) $('camera-mode').value = 'stream';
  $('camera-user').disabled = !canRelay;
  $('camera-password').disabled = !canRelay;
  let hint = 'camera.relay.hint';
  if (rtsp && !cameraState.rtspAvailable) hint = 'error.camera_rtsp_unsupported';
  else if (!cameraState.relayAvailable) hint = 'camera.relay.unsupported';
  else if (rtsp) hint = 'camera.relay.rtsp';
  else if (https) hint = 'camera.relay.https';
  $('camera-relay-hint').textContent = I18n.t(hint);
}

function showCamera(camera) {
  cameraState = { ...cameraState, ...camera };
  $('camera-address').value = camera.address;
  $('camera-mode').value = camera.mode;
  $('camera-relay').checked = camera.relay !== false;
  $('camera-user').value = '';
  $('camera-password').value = '';
  $('camera-remove').hidden = !camera.address;
  $('camera-forget').hidden = !camera.credentials;
  renderCameraRelay();
}

async function saveCamera(body) {
  const form = $('camera');
  const { ok, data } = await Api.call('PUT', '/api/camera', body);
  if (data.error === 'pin_required') return;
  if (!ok) return report(form, 'error', I18n.t(`error.${data.error}`));
  showCamera(data);
  report(form, 'ok', I18n.t(data.address ? 'settings.saved' : 'camera.removed'));
}

// A stream picked in the Camera search (camerasearch.js): in the fields, to
// be saved like one typed by hand.
function fillCamera({ address, mode, user, password }) {
  $('camera-address').value = address;
  $('camera-mode').value = mode;
  $('camera-user').value = user;
  $('camera-password').value = password;
  $('camera-address').dispatchEvent(new Event('input'));
  $('camera').querySelector('button.primary').focus();
}

async function cameraSection() {
  showCamera((await Api.call('GET', '/api/camera')).data);
  $('camera-address').addEventListener('input', () => { moveLoginOutOfAddress(); renderCameraRelay(); });
  $('camera-user').addEventListener('input', renderCameraRelay);
  $('camera').addEventListener('submit', event => {
    event.preventDefault();
    moveLoginOutOfAddress();
    const body = { address: $('camera-address').value.trim(), mode: $('camera-mode').value };
    if (!$('camera-relay').disabled) body.relay = $('camera-relay').checked;
    // Left empty: the robot keeps the saved login, for the same camera.
    if ($('camera-user').value.trim()) body.user = $('camera-user').value.trim();
    if ($('camera-password').value) body.password = $('camera-password').value;
    saveCamera(body);
  });
  $('camera-forget').addEventListener('click', () => saveCamera({
    address: $('camera-address').value.trim(), mode: $('camera-mode').value, credentials: false,
  }));
  CameraSearch.init({ relayAvailable: () => cameraState.relayAvailable, rtspAvailable: () => cameraState.rtspAvailable, fill: fillCamera });
  $('camera-remove').addEventListener('click', () => saveCamera({ address: '', mode: $('camera-mode').value }));
}

// --- Robot name and interface language ----------------------------------------

// Mirrors the firmware's hostname rule (lib/identity) for the live preview.
// A name giving "catwandconnect" answers at the robot's default address,
// which carries part of its Device ID (#195).
function hostnameFor(name, info) {
  const host = name.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase()
    .replace(/[^a-z0-9]+/g, '-').replace(/^-+/, '').slice(0, 32).replace(/-+$/, '');
  if (!host || host === 'catwandconnect') return (info.defaultHostname || 'catwandconnect.local').replace(/\.local$/, '');
  return host;
}

function deviceSection(info) {
  $('name').value = info.name;
  const preview = () => { $('address').textContent = `${hostnameFor($('name').value, info)}.local`; };
  $('name').addEventListener('input', preview);
  preview();

  const select = $('language');
  select.append(new Option(I18n.t('settings.language.auto'), 'auto'));
  for (const [code, label] of Object.entries(I18n.LANGUAGES)) select.append(new Option(label, code));
  select.value = I18n.preference();
  // The language is a per-browser choice: apply it at once, no restart.
  select.addEventListener('change', () => {
    I18n.setPreference(select.value);
    location.reload();
  });

  // The colour is a per-browser choice too: it changes at once.
  const accent = $('accent');
  for (const color of Theme.COLORS) accent.append(new Option(I18n.t(`settings.accent.${color}`), color));
  accent.value = Theme.preference();
  accent.addEventListener('change', () => Theme.setPreference(accent.value));

  $('device').addEventListener('submit', async event => {
    event.preventDefault();
    const { ok, data: result } = await Api.call('PUT', '/api/device', { name: $('name').value.trim() });
    if (result.error === 'pin_required') return;
    if (!ok) return report($('device'), 'error', I18n.t(`error.${result.error}`));
    report($('device'), 'ok', I18n.t('settings.name_saved', { host: result.hostname }));
    setTimeout(() => { location.href = `http://${result.hostname}/settings.html`; }, 8000);
  });
}

// --- Home Assistant over MQTT (/api/mqtt) ------------------------------------------

function showMqtt(mqtt) {
  $('mqtt-enabled').checked = mqtt.enabled;
  $('mqtt-host').value = mqtt.host;
  $('mqtt-port').value = mqtt.port;
  $('mqtt-user').value = mqtt.user;
  $('mqtt-password').value = '';
  $('mqtt-password').placeholder = mqtt.passwordSet ? I18n.t('mqtt.password_kept') : '';
  $('mqtt-status').textContent = mqttStatus(mqtt);
}

function mqttStatus(mqtt) {
  if (!mqtt.enabled) return I18n.t('mqtt.off');
  if (mqtt.connected) return I18n.t('mqtt.connected');
  return mqtt.error ? I18n.t(`mqtt.error.${mqtt.error}`) : I18n.t('mqtt.connecting');
}

async function mqttSection() {
  showMqtt((await Api.call('GET', '/api/mqtt')).data);
  // Follow the connection for a while after a change.
  setInterval(async () => {
    if (document.activeElement?.closest('#mqtt')) return;  // don't overwrite what is being typed
    const { data } = await Api.call('GET', '/api/mqtt');
    $('mqtt-status').textContent = mqttStatus(data);
  }, 3000);

  $('mqtt').addEventListener('submit', async event => {
    event.preventDefault();
    const body = {
      enabled: $('mqtt-enabled').checked,
      host: $('mqtt-host').value.trim(),
      port: Number($('mqtt-port').value) || 1883,
      user: $('mqtt-user').value.trim(),
    };
    if ($('mqtt-password').value) body.password = $('mqtt-password').value;
    if (!body.user) body.password = '';
    const { ok, data } = await Api.call('PUT', '/api/mqtt', body);
    if (data.error === 'pin_required') return;
    if (!ok) return report($('mqtt'), 'error', I18n.t(`error.${data.error}`));
    showMqtt(data);
    report($('mqtt'), 'ok', I18n.t('settings.saved'));
  });
}

// --- Remote access (/api/remote-access) -------------------------------------------

// What differs between the Remote access providers on this form.
const REMOTE_PROVIDERS = {
  tailscale: { key: 'remote.key', hint: 'remote.key.hint', link: 'remote.key.link',
    keys: 'https://login.tailscale.com/admin/settings/keys', placeholder: 'tskey-auth-…' },
  netbird: { key: 'remote.key.netbird', hint: 'remote.key.hint.netbird', link: 'remote.key.link.netbird',
    keys: 'https://app.netbird.io/setup-keys', placeholder: 'XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX' },
  // The owner's own server: a whole configuration instead of a key.
  wireguard: { key: 'remote.key.wireguard', hint: 'remote.key.hint.wireguard', config: true,
    placeholder: '[Interface]\nPrivateKey = …\nAddress = 10.8.0.5/24\n\n[Peer]\nPublicKey = …\nAllowedIPs = 10.8.0.0/24\nEndpoint = vpn.example.com:51820' },
};
const NETBIRD_CLOUD = 'https://api.netbird.io';
let remoteSaved = null;  // the last GET/PUT /api/remote-access

function remoteState(data) {
  return I18n.t(`remote.state.${data.state}`);
}

// An error in the chosen provider's words when it has its own
// (error.invalid_key.netbird, .headscale for Tailscale with the owner's server).
function remoteError(error, provider) {
  if (provider === 'tailscale' && $('remote-headscale-url').value.trim()) provider = 'headscale';
  const own = `error.${error}.${provider}`;
  return I18n.t(I18n.t(own) !== own ? own : `error.${error}`);
}

// Key and server fields for the provider picked in the list.
function showRemoteProvider() {
  const provider = $('remote-provider').value;
  const p = REMOTE_PROVIDERS[provider] || REMOTE_PROVIDERS.tailscale;
  const netbird = provider === 'netbird';
  $('remote-server-row').hidden = !netbird;
  $('remote-server-hint').hidden = !netbird;
  $('remote-headscale').hidden = provider !== 'tailscale';
  $('remote-key-label').textContent = I18n.t(p.key);
  $('remote-key-hint-text').textContent = I18n.t(p.hint);
  $('remote-key-link').hidden = !p.link;
  if (p.link) {
    $('remote-key-link').textContent = I18n.t(p.link);
    $('remote-key-link').href = p.keys;
  }
  $('remote-key-row').hidden = !!p.config;
  $('remote-config-row').hidden = !p.config;
  // Already on with this provider: a new key is only needed to replace an expired one.
  const same = remoteSaved?.enabled && remoteSaved.provider === provider;
  $(p.config ? 'remote-config' : 'remote-key').placeholder = same ? I18n.t('remote.key.keep') : p.placeholder;
}

// What the robot reports, followed by the poll; the choices being made on the
// form are showRemote()'s.
function showRemoteStatus(data) {
  // Connected: the wizard opens on the address and its QR code.
  $('remote-wizard').textContent = I18n.t(data.state.startsWith('connected') ? 'remote.wizard.show' : 'remote.wizard.open');
  $('remote-status').textContent = remoteState(data);
  $('remote-problem').hidden = !data.problem;
  $('remote-problem').textContent = data.problem ? I18n.t(`remote.problem.${data.problem}`) : '';
  $('remote-address').textContent = data.address ? `http://${data.address}/` : '';
  $('remote-address-row').hidden = !data.address;
  $('remote-name').textContent = data.deviceName || '';
  $('remote-name-row').hidden = !data.enabled || !data.deviceName;
  const expiry = data.keyExpiry ? new Date(data.keyExpiry * 1000) : null;
  $('remote-expiry').textContent = expiry ? expiry.toLocaleDateString(document.documentElement.lang) : '';
  $('remote-expiry-row').hidden = !data.enabled || !expiry;
}

// The whole form, on the first load and after a save.
function showRemote(data) {
  remoteSaved = data;
  const unsupported = data.state === 'unsupported';
  $('remote-unsupported').hidden = !unsupported;
  $('remote-wizard').hidden = unsupported;
  $('remote-enabled').disabled = unsupported;
  $('remote-enabled').checked = data.enabled;
  // The providers this board can run (all need PSRAM).
  const providers = (data.providers || [{ id: data.provider, available: !unsupported }]).filter(p => p.available || p.id === data.provider);
  const list = $('remote-provider');
  list.innerHTML = providers.map(p => `<option value="${p.id}">${I18n.t(`remote.provider.${p.id}`)}</option>`).join('');
  list.value = data.provider;
  list.disabled = unsupported;
  const server = data.managementUrl && data.managementUrl !== NETBIRD_CLOUD ? data.managementUrl : '';
  $('remote-server').value = data.provider === 'netbird' ? server : '';
  const headscale = data.provider === 'tailscale' ? server : '';
  $('remote-headscale-url').value = headscale;
  if (headscale) $('remote-headscale').open = true;
  // A key or a configuration, which holds a private key, doesn't stay on the page.
  $('remote-key').value = '';
  $('remote-config').value = '';
  showRemoteStatus(data);
  showRemoteProvider();
}

async function remoteSection() {
  showRemote((await Api.call('GET', '/api/remote-access')).data);
  setInterval(async () => {
    showRemoteStatus((await Api.call('GET', '/api/remote-access')).data);
  }, 3000);

  $('remote-provider').addEventListener('change', showRemoteProvider);
  $('remote').addEventListener('submit', async event => {
    event.preventDefault();
    const provider = $('remote-provider').value;
    const body = { enabled: $('remote-enabled').checked };
    const key = $(REMOTE_PROVIDERS[provider]?.config ? 'remote-config' : 'remote-key').value.trim();
    if (body.enabled) {
      body.provider = provider;
      if (key) body.key = key;
      if (provider === 'netbird') body.managementUrl = $('remote-server').value.trim();
      if (provider === 'tailscale') body.managementUrl = $('remote-headscale-url').value.trim();
    }
    // Turned off, or on with a new key or another service: the robot leaves
    // the network this page may have been opened through.
    const leaves = !body.enabled || body.key || provider !== remoteSaved.provider;
    if (leaves && !(await Updates.confirmRemote('remote.leave_confirm')).ok) return;
    const { ok, data } = await Api.call('PUT', '/api/remote-access', body);
    if (data.error === 'pin_required') return;
    if (!ok) return report($('remote'), 'error', remoteError(data.error, provider));
    showRemote(data);
    report($('remote'), 'ok', I18n.t(body.enabled ? 'settings.saved' : 'remote.turned_off'));
  });
}

// --- Settings PIN ---------------------------------------------------------------

async function securitySection() {
  const state = (await Api.call('GET', '/api/auth')).data;
  $('pin-status').textContent = I18n.t(state.enabled ? 'security.on' : 'security.off');
  $('pin-remove').hidden = !state.enabled;
}

async function savePin(pin) {
  const { ok, data } = await Api.call('PUT', '/api/auth/pin', { pin });
  if (data.error === 'pin_required') return;
  if (!ok) return report($('security'), 'error', I18n.t(`error.${data.error}`));
  Api.setToken(data.token || '');
  $('pin').value = '';
  report($('security'), 'ok', I18n.t(data.enabled ? 'security.saved' : 'security.removed'));
  securitySection();
}

// --- Firmware update: one tap from the Update feed, or a file (/api/update) ------

let robotInfo = null;
let offer = null;  // the last check's result

function updateMessage(kind, text) {
  $('update-message').dataset.kind = kind;
  $('update-message').textContent = text;
}

function showOffer(result) {
  offer = result;
  const available = result.state === 'available';
  $('update-status').textContent = available ? '' : I18n.t(result.state === 'error' ? 'update.error' : 'update.current');
  $('update-retry').hidden = result.state !== 'error';
  $('update-available').hidden = !available;
  if (!available) {
    $('update-confirm').hidden = true;
    return;
  }
  $('update-title').textContent = I18n.t('update.available', { version: result.version });
  $('update-summary').textContent = result.summary;
  $('update-summary').hidden = !result.summary;
  $('update-notes').href = result.notes;
  $('update-notes').hidden = !result.notes;
}

async function checkNow() {
  $('update-status').textContent = I18n.t('update.checking');
  $('update-retry').hidden = true;
  showOffer(await Updates.check(robotInfo));
}

async function saveChannel() {
  const select = $('update-channel');
  const { ok, data } = await Api.call('PUT', '/api/settings', { channel: select.value });
  if (!ok) {
    select.value = robotInfo.channel || Updates.channelOf(robotInfo);
    if (data.error !== 'pin_required') updateMessage('error', I18n.t(`error.${data.error}`));
    return;
  }
  robotInfo.channel = data.channel;
  updateMessage('ok', I18n.t('settings.saved'));
  checkNow();
}

// After the confirmation: the browser downloads the image, then uploads it.
async function installUpdate() {
  $('update-confirm').hidden = true;
  const why = await Updates.blocker();
  if (why) {
    $('update-available').hidden = false;
    return updateMessage('error', I18n.t(why));
  }
  const progress = $('update-progress');
  const show = value => { progress.value = value; };
  progress.hidden = false;
  show(0);
  updateMessage('', I18n.t('update.downloading'));
  let file;
  try {
    file = await Updates.download(offer.url, show);
  } catch {
    progress.hidden = true;
    $('update-available').hidden = false;
    return updateMessage('error', I18n.t('update.download_failed'));
  }
  show(0);
  updateMessage('', I18n.t('firmware.uploading'));
  const result = await Updates.upload(file, offer.url.split('/').pop(), show);
  if (result.status !== 200) {
    progress.hidden = true;
    $('update-available').hidden = false;
    if (result.data.error === 'pin_required') return updateMessage('', '');
    updateMessage('error', I18n.t(`error.${result.data.error || 'update_failed'}`));
    $('update-message').insertAdjacentHTML('beforeend', ` <a href="help.html">${I18n.t('help.stuck')}</a>`);
    return;
  }
  progress.hidden = true;
  updateMessage('', I18n.t('update.restarting'));
  const after = await Updates.waitForRestart(robotInfo);
  if (!after) return updateMessage('error', I18n.t('update.not_back'));
  updateMessage('ok', I18n.t('update.done', { version: after.version }));
  setTimeout(() => location.reload(), 3000);
}

function openConfirm() {
  $('update-confirm-text').textContent = I18n.t('update.confirm', { version: offer.version });
  $('update-available').hidden = true;
  $('update-confirm').hidden = false;
  updateMessage('', '');
  $('update-confirm-go').focus();
  $('update-confirm').scrollIntoView({ block: 'center' });
}

async function updateSection(info) {
  robotInfo = info;
  $('firmware-version').textContent = info.version;
  $('update-channel').value = Updates.channelOf(info);
  $('update-channel').addEventListener('change', saveChannel);
  $('update-retry').addEventListener('click', checkNow);
  $('update-start').addEventListener('click', openConfirm);
  $('update-confirm-go').addEventListener('click', installUpdate);
  $('update-confirm-cancel').addEventListener('click', () => {
    $('update-confirm').hidden = true;
    $('update-available').hidden = false;
    $('update-start').focus();
  });
  $('update-status').textContent = I18n.t('update.checking');
  // The main screen's Update button lands here with ?update=1: straight to the confirmation.
  const fromBanner = new URLSearchParams(location.search).has('update');
  if (fromBanner) history.replaceState(null, '', `settings.html${location.hash}`);
  await Updates.watch(result => {
    // Keep a confirmation or an install in progress as it is.
    if (!$('update-confirm').hidden || !$('update-progress').hidden) return;
    showOffer(result);
  });
  if (fromBanner && offer?.state === 'available') openConfirm();
}

// XHR rather than fetch, for upload progress.
function uploadFirmware(file, remoteConfirmed) {
  return new Promise(resolve => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/update');
    if (Api.token()) xhr.setRequestHeader('Authorization', `Bearer ${Api.token()}`);
    if (remoteConfirmed) xhr.setRequestHeader('X-Remote-Confirm', '1');
    xhr.upload.onprogress = event => {
      if (event.lengthComputable) $('firmware-progress').value = Math.round((event.loaded / event.total) * 100);
    };
    xhr.onload = () => {
      let data = {};
      try { data = JSON.parse(xhr.responseText); } catch { /* not JSON */ }
      resolve({ status: xhr.status, data });
    };
    xhr.onerror = () => resolve({ status: 0, data: { error: 'upload_interrupted' } });
    const form = new FormData();
    form.append('firmware', file, file.name);
    xhr.send(form);
  });
}

async function updateFirmware() {
  const form = $('firmware');
  const file = $('firmware-file').files[0];
  if (!file) return;
  const remote = await Updates.confirmRemote();
  if (!remote.ok) return;
  const button = form.querySelector('button');
  button.disabled = true;
  $('firmware-progress').hidden = false;
  $('firmware-progress').value = 0;
  report(form, '', I18n.t('firmware.uploading'));

  let result = await uploadFirmware(file, remote.header);
  if (result.status === 401 && (await Api.askPin())) result = await uploadFirmware(file, remote.header);

  button.disabled = false;
  if (result.status === 200) {
    report(form, 'ok', I18n.t('firmware.done'));
    setTimeout(() => location.reload(), 15000);
  } else if (result.data.error !== 'pin_required') {
    $('firmware-progress').hidden = true;
    report(form, 'error', I18n.t(`error.${result.data.error || 'update_failed'}`));
    form.querySelector('.message').insertAdjacentHTML('beforeend', ` <a href="help.html">${I18n.t('help.stuck')}</a>`);
  } else {
    $('firmware-progress').hidden = true;
    report(form, '', '');
  }
}

// --- Wi-Fi: network, addresses, and the setup page to join or change it -------

let robotHost = '';  // the robot's .local name, for the home-screen tip
$('home-screen').addEventListener('click', () => HomeScreen.open(robotHost));

async function wifiSection() {
  try {
    const status = await (await fetch('/api/wifi/status')).json();
    const connected = status.mode === 'connected';
    $('wifi-state').textContent = connected
      ? I18n.t('settings.wifi.connected', { ssid: status.ssid })
      : I18n.t('settings.wifi.hotspot');
    $('wifi-details').hidden = !connected;
    $('wifi-ssid').textContent = status.ssid || '';
    $('wifi-ip').textContent = status.ip || '';
    $('wifi-host').textContent = status.host ? `http://${status.host}/` : '';
    robotHost = status.host || '';
    // On the hotspot nothing is lost: straight to the setup page.
    $('wifi-setup').hidden = connected;
    $('wifi-change').hidden = !connected;
    // Phones open hotspot pages in a sign-in window that cannot pick files.
    $('firmware-hotspot').hidden = connected;
    $('firmware-address').textContent = `http://${location.host}/settings.html#robot`;
  } catch {
    $('wifi-state').textContent = '';
  }
}

// Changing network moves the robot away from this phone: say so first.
$('wifi-change').addEventListener('click', () => {
  $('wifi-confirm').hidden = false;
  $('wifi-change').hidden = true;
  $('wifi-confirm-go').focus();
});
$('wifi-confirm-cancel').addEventListener('click', () => {
  $('wifi-confirm').hidden = true;
  $('wifi-change').hidden = false;
  $('wifi-change').focus();
});

$('firmware-copy').addEventListener('click', async () => {
  const text = $('firmware-address').textContent;
  try {
    await navigator.clipboard.writeText(text);
  } catch {
    // No clipboard in sign-in windows or over http: select the text instead.
    getSelection().selectAllChildren($('firmware-address'));
  }
  $('firmware-copy').textContent = I18n.t('firmware.copied');
});

// --- Tabs: one entry per tab, the open one is in the URL hash -----------------

const TABS = [
  { id: 'motion', label: 'settings.tab.motion' },
  { id: 'schedule', label: 'settings.tab.schedule' },
  { id: 'hardware', label: 'settings.tab.hardware' },
  { id: 'network', label: 'settings.tab.network' },
  { id: 'robot', label: 'settings.tab.robot' },
];

function showTab(id, focus = false) {
  const tab = TABS.find(t => t.id === id) || TABS[0];
  for (const t of TABS) {
    const button = $(`tab-button-${t.id}`);
    const selected = t === tab;
    button.setAttribute('aria-selected', String(selected));
    button.tabIndex = selected ? 0 : -1;
    $(`tab-${t.id}`).hidden = !selected;
  }
  if (focus) $(`tab-button-${tab.id}`).focus();
  // Some tab ids are also form ids (#motion, #schedule, #hardware): don't let the hash
  // scroll the page to them, start each tab at the top.
  window.scrollTo(0, 0);
  if (location.hash.slice(1) !== tab.id) history.replaceState(null, '', `#${tab.id}`);
}

function tabs() {
  const bar = $('tabs');
  bar.innerHTML = TABS.map(t => `
    <button type="button" role="tab" id="tab-button-${t.id}" aria-controls="tab-${t.id}">${I18n.t(t.label)}</button>`).join('');
  for (const t of TABS) {
    $(`tab-${t.id}`).setAttribute('aria-labelledby', `tab-button-${t.id}`);
    $(`tab-button-${t.id}`).addEventListener('click', () => showTab(t.id));
  }
  bar.addEventListener('keydown', event => {
    const step = { ArrowRight: 1, ArrowLeft: -1 }[event.key];
    if (!step) return;
    const current = TABS.findIndex(t => $(`tab-button-${t.id}`).getAttribute('aria-selected') === 'true');
    showTab(TABS[(current + step + TABS.length) % TABS.length].id, true);
    event.preventDefault();
  });
  window.addEventListener('hashchange', () => showTab(location.hash.slice(1)));
  showTab(location.hash.slice(1));
  requestAnimationFrame(() => window.scrollTo(0, 0));  // after the browser's own jump to the hash
}

async function start() {
  axisFields($('limits-axes'), LIMITS);
  axisFields($('motion-axes'), MOTION);
  await I18n.load();
  tabs();
  const info = await (await fetch('/api/info')).json();
  deviceSection(info);
  wifiSection();
  updateSection(info);
  $('firmware').addEventListener('submit', event => {
    event.preventDefault();
    updateFirmware();
  });
  const settings = await (await fetch('/api/settings')).json();
  fill(settings, LIMITS);
  fill(settings, MOTION);
  Schedule.init(settings);

  await mqttSection();
  await remoteSection();
  await securitySection();
  $('security').addEventListener('submit', event => {
    event.preventDefault();
    savePin($('pin').value);
  });
  $('pin-remove').addEventListener('click', () => savePin(''));

  hardwareFields(await (await fetch('/api/hardware')).json());
  $('hardware').addEventListener('submit', event => {
    event.preventDefault();
    saveHardware($('hardware'));
  });
  await cameraSection();

  for (const [form, fields] of [[$('limits'), LIMITS], [$('motion'), MOTION]]) {
    form.addEventListener('submit', event => {
      event.preventDefault();
      save(form, collect(fields), fields);
    });
  }
}

start();