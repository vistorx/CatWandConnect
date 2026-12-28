// Calls the Device API (docs/api.md). Adds the settings-PIN session token and,
// when the robot answers "pin_required", asks for the PIN and retries. Also
// keeps the pages' live connection (/ws).
const Api = (() => {
  const TOKEN_KEY = 'cwc.token';

  function token() {
    try {
      return sessionStorage.getItem(TOKEN_KEY) || '';
    } catch {
      return '';
    }
  }

  function setToken(value) {
    try {
      if (value) sessionStorage.setItem(TOKEN_KEY, value);
      else sessionStorage.removeItem(TOKEN_KEY);
    } catch {
      // Private browsing: the PIN will be asked again after a reload.
    }
  }

  // Sends a JSON body with `method`; returns { ok, status, data }.
  async function call(method, path, body) {
    const headers = { 'Content-Type': 'application/json' };
    if (token()) headers.Authorization = `Bearer ${token()}`;
    const response = await fetch(path, { method, headers, body: body === undefined ? undefined : JSON.stringify(body) });
    let data = {};
    try { data = await response.json(); } catch { /* empty body */ }

    if (response.status === 401 && data.error === 'pin_required') {
      setToken('');
      if (await askPin()) return call(method, path, body);
    }
    return { ok: response.ok, status: response.status, data };
  }

  // Shows the PIN dialog until the PIN is right or the person cancels.
  function askPin() {
    return new Promise(resolve => {
      const dialog = document.createElement('dialog');
      dialog.className = 'pin-dialog';
      dialog.innerHTML = `
        <form method="dialog">
          <h2>${I18n.t('pin.title')}</h2>
          <p class="hint">${I18n.t('pin.text')}</p>
          <input type="password" inputmode="numeric" autocomplete="off" pattern="[0-9]*" maxlength="8" required>
          <p class="message" data-kind="error"></p>
          <div class="actions">
            <button class="primary" value="ok">${I18n.t('pin.unlock')}</button>
            <button class="secondary" value="cancel" formnovalidate>${I18n.t('calibration.cancel')}</button>
          </div>
        </form>`;
      document.body.append(dialog);
      const input = dialog.querySelector('input');
      const message = dialog.querySelector('.message');

      dialog.querySelector('form').addEventListener('submit', async event => {
        if (event.submitter?.value === 'cancel') return;
        event.preventDefault();
        const response = await fetch('/api/auth/unlock', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ pin: input.value }),
        });
        const result = await response.json();
        if (response.ok) {
          setToken(result.token);
          dialog.close('ok');
          return;
        }
        input.value = '';
        if (result.retryAfter) {
          lockFor(result.retryAfter);
        } else {
          message.textContent = I18n.t('pin.wrong');
          input.focus();
        }
      });
      // Counts the lockout down on screen; the robot refuses tries until then.
      let countdown = null;
      const unlockButton = dialog.querySelector('button[value="ok"]');
      function lockFor(seconds) {
        clearInterval(countdown);
        const until = Date.now() + seconds * 1000;
        const tick = () => {
          const left = Math.ceil((until - Date.now()) / 1000);
          if (left <= 0) {
            clearInterval(countdown);
            message.textContent = '';
            unlockButton.disabled = false;
            input.disabled = false;
            input.focus();
            return;
          }
          message.textContent = I18n.t('pin.locked', { seconds: left });
        };
        unlockButton.disabled = true;
        input.disabled = true;
        tick();
        countdown = setInterval(tick, 1000);
      }
      dialog.addEventListener('close', () => {
        clearInterval(countdown);
        dialog.remove();
        resolve(dialog.returnValue === 'ok');
      });
      dialog.showModal();
      input.focus();
    });
  }

  // The robot sends its state at least every 2 s. A robot that restarts or loses
  // its Wi-Fi doesn't close the connection, and the browser can take a minute to
  // notice: silence for this long means the connection is dead.
  const SILENCE_MS = 8000;
  const RETRY_MS = 2000;

  // Keeps a connection to /ws open. `onMessage` gets each message, parsed;
  // `onOpen` and `onClose` are optional. Returns { send(message) }.
  function live({ onMessage, onOpen, onClose }) {
    let socket = null;
    let heardAt = 0;

    function connect() {
      const mine = new WebSocket(`ws://${location.host}/ws`);
      socket = mine;
      heardAt = Date.now();
      mine.onopen = () => {
        if (socket !== mine) return;
        heardAt = Date.now();
        onOpen?.();
      };
      mine.onmessage = event => {
        if (socket !== mine) return;
        heardAt = Date.now();
        onMessage(JSON.parse(event.data));
      };
      mine.onclose = () => lost(mine);
    }

    // Once per connection: a dead one may only report its end much later.
    function lost(which) {
      if (socket !== which) return;
      socket = null;
      onClose?.();
      setTimeout(connect, RETRY_MS);
    }

    setInterval(() => {
      if (!socket || Date.now() - heardAt < SILENCE_MS) return;
      const dead = socket;
      lost(dead);
      dead.close();
    }, 1000);
    connect();

    return {
      send(message) {
        if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(message));
      },
    };
  }

  return { call, askPin, setToken, token, live };
})();
