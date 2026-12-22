// Settings → Schedule: the Time slots and the guards of automatic starts
// (GET/PUT /api/schedule, docs/api.md). Used by settings.js.
const Schedule = (() => {
  const MAX_SLOTS = 8;
  const DAY = 24 * 60;
  let sessionMinutes = 10;  // the robot's Session duration
  let calibrated = true;
  let saved = null;  // as last loaded; null until the robot answered

  const minutesOf = text => Number(text.slice(0, 2)) * 60 + Number(text.slice(3, 5));
  const timeOf = minutes => `${String(Math.floor(minutes / 60)).padStart(2, '0')}:${String(minutes % 60).padStart(2, '0')}`;

  // Monday first, in the page's language; 2024-01-01 was a Monday.
  function dayName(day, style) {
    return new Date(Date.UTC(2024, 0, 1 + day))
      .toLocaleDateString(document.documentElement.lang, { weekday: style, timeZone: 'UTC' }).replace(/\.$/, '');
  }
  const dayList = days => (days.length === 7 ? I18n.t('schedule.every_day') : days.map(day => dayName(day, 'short')).join(', '));

  // --- Slots -------------------------------------------------------------------

  const cards = () => [...$('schedule-slots').children];

  function addSlot(slot) {
    const card = document.createElement('fieldset');
    card.className = 'slot';
    const durations = Array.from({ length: 60 }, (_, i) => `<option value="${i + 1}">${i + 1} ${I18n.t('play.minutes')}</option>`).join('');
    card.innerHTML = `
      <label class="slot-row"><span>${I18n.t('schedule.slot.start')}</span>
        <input type="time" class="slot-start" required></label>
      <label class="slot-row"><span>${I18n.t('schedule.slot.duration')}</span>
        <select class="slot-minutes">
          <option value="">${I18n.t('schedule.slot.session_duration', { minutes: sessionMinutes })}</option>${durations}
        </select></label>
      <div class="slot-days" role="group" aria-label="${I18n.t('schedule.slot.days')}">${Array.from({ length: 7 }, (_, day) => `
        <label><input type="checkbox" value="${day}" aria-label="${dayName(day, 'long')}"><span aria-hidden="true">${dayName(day, 'short')}</span></label>`).join('')}
      </div>
      <p class="slot-warning" role="status" hidden></p>
      <button type="button" class="text-button slot-remove">${I18n.t('schedule.slot.remove')}</button>`;
    card.querySelector('.slot-start').value = slot.start;
    card.querySelector('.slot-minutes').value = slot.minutes ?? '';
    card.querySelectorAll('.slot-days input').forEach((box, day) => { box.checked = !!(slot.days & (1 << day)); });
    card.querySelector('.slot-remove').addEventListener('click', () => { card.remove(); refresh(); });
    $('schedule-slots').append(card);
    return card;
  }

  const readSlot = card => ({
    start: card.querySelector('.slot-start').value,
    days: [...card.querySelectorAll('.slot-days input')].reduce((mask, box, day) => mask | (box.checked ? 1 << day : 0), 0),
    minutes: Number(card.querySelector('.slot-minutes').value) || null,
  });

  // A new slot every day at 18:00, or the next hour no other slot has.
  function newSlot() {
    const taken = cards().map(card => readSlot(card).start);
    let start = 18 * 60;
    while (taken.includes(timeOf(start))) start = (start + 60) % DAY;
    return { start: timeOf(start), days: 127, minutes: null };
  }

  // --- What the guards would refuse ----------------------------------------------

  function read() {
    return {
      enabled: $('schedule-enabled').checked,
      automatic: $('schedule-automatic').checked,
      slots: cards().map(readSlot),
      restMinutes: Number($('schedule-rest').value),
      dailyLimit: Number($('schedule-limit').value),
      quietHours: { enabled: $('schedule-quiet').checked, from: $('schedule-quiet-from').value, to: $('schedule-quiet-to').value },
      zone: $('schedule-zone').value,
    };
  }

  function isQuiet(quiet, minute) {
    if (!quiet.enabled || !quiet.from || !quiet.to) return false;
    const from = minutesOf(quiet.from);
    const to = minutesOf(quiet.to);
    return from < to ? minute >= from && minute < to : minute >= from || minute < to;
  }

  // Plays an ordinary week (after a first one, so Sunday leads to Monday) with
  // the slots alone: for each slot, the days each guard would refuse it.
  function refusals({ slots, restMinutes, dailyLimit, quietHours }) {
    const found = slots.map(() => ({ quiet: false, rest: [], limit: [] }));
    const starts = [];
    slots.forEach((slot, index) => {
      if (!slot.start) return;
      const minute = minutesOf(slot.start);
      if (isQuiet(quietHours, minute)) { found[index].quiet = true; return; }
      for (let day = 0; day < 14; day++) {
        if (slot.days & (1 << (day % 7))) starts.push({ index, day, at: day * DAY + minute, minutes: slot.minutes || sessionMinutes });
      }
    });
    starts.sort((a, b) => a.at - b.at);
    let restUntil = -1;
    let counted = { day: -1, count: 0 };
    for (const start of starts) {
      if (counted.day !== start.day) counted = { day: start.day, count: 0 };
      const refused = start.at < restUntil ? 'rest' : dailyLimit && counted.count >= dailyLimit ? 'limit' : '';
      if (refused) {
        if (start.day >= 7) found[start.index][refused].push(start.day - 7);
        continue;
      }
      counted.count++;
      // A session ends just after its last minute: a slot right then is still refused.
      restUntil = start.at + start.minutes + Math.max(restMinutes, 1);
    }
    return found;
  }

  function refresh() {
    const list = cards();
    $('schedule-add').disabled = list.length >= MAX_SLOTS;
    const quiet = $('schedule-quiet').checked;
    $('schedule-quiet-times').hidden = !quiet;
    for (const id of ['schedule-quiet-from', 'schedule-quiet-to']) $(id).disabled = !quiet;
    refusals(read()).forEach((found, index) => {
      const lines = [];
      if (found.quiet) lines.push(I18n.t('schedule.warn.quiet'));
      if (found.rest.length) lines.push(I18n.t('schedule.warn.rest', { days: dayList(found.rest) }));
      if (found.limit.length) lines.push(I18n.t('schedule.warn.limit', { days: dayList(found.limit) }));
      const warning = list[index].querySelector('.slot-warning');
      warning.textContent = lines.join(' ');
      warning.hidden = !lines.length;
    });
  }

  // --- Page ------------------------------------------------------------------------

  // Why nothing will start, or when the next slot does.
  function showStatus(data) {
    let text;
    if (!data.slots.length) text = I18n.t('schedule.status.empty');
    else if (!data.enabled) text = I18n.t('schedule.status.off');
    else if (!data.automatic) text = I18n.t('schedule.status.automatic_off');
    else if (!calibrated) text = I18n.t('schedule.status.uncalibrated');
    else if (!data.clockSet) text = I18n.t('schedule.waiting');
    else if (data.next === null) text = I18n.t('schedule.status.quiet');
    else text = I18n.t('schedule.next', { when: RobotTime.when(data.next, data.zone) });
    $('schedule-status').textContent = text;
  }

  function zoneOptions(saved) {
    let zones = [];
    try { zones = Intl.supportedValuesOf('timeZone'); } catch { /* older browser: its own zone only */ }
    const list = [...new Set([...zones, RobotTime.zone, saved, 'UTC'].filter(Boolean))].sort();
    $('schedule-zone').replaceChildren(...list.map(zone => new Option(zone.replaceAll('_', ' '), zone)));
    $('schedule-zone').value = saved || RobotTime.zone || 'UTC';
  }

  function show(data) {
    saved = data;
    $('schedule-enabled').checked = data.enabled;
    $('schedule-automatic').checked = data.automatic;
    $('schedule-slots').replaceChildren();
    data.slots.forEach(addSlot);
    $('schedule-rest').value = data.restMinutes;
    $('schedule-limit').value = data.dailyLimit;
    $('schedule-quiet').checked = data.quietHours.enabled;
    $('schedule-quiet-from').value = data.quietHours.from;
    $('schedule-quiet-to').value = data.quietHours.to;
    zoneOptions(data.zone);
    showStatus(data);
    refresh();
  }

  async function save() {
    const form = $('schedule');
    const body = read();
    try {
      body.offsets = RobotTime.offsets(body.zone);
    } catch {
      return report(form, 'error', I18n.t('error.invalid_zone'));
    }
    if (!body.quietHours.enabled) delete body.quietHours.from, delete body.quietHours.to;
    // The switches are in Home Assistant too: one not touched here stays as it
    // is on the robot now, not as this page loaded it.
    for (const flag of ['enabled', 'automatic']) if (body[flag] === saved[flag]) delete body[flag];
    let answer;
    form.inert = true;  // an edit made meanwhile would be lost
    try {
      answer = await Api.call('PUT', '/api/schedule', body);
    } catch {
      return report(form, 'error', I18n.t('link.offline'));
    } finally {
      form.inert = false;
    }
    const { ok, data } = answer;
    if (data.error === 'pin_required') return;
    if (!ok) return report(form, 'error', I18n.t(`error.${data.error}`));
    show(data);
    report(form, 'ok', I18n.t('settings.saved'));
  }

  async function init(settings) {
    sessionMinutes = settings.sessionMinutes;
    calibrated = settings.calibrated;
    await RobotTime.sent;  // so the next start is known
    const load = async () => {
      try {
        const { ok, data } = await Api.call('GET', '/api/schedule');
        return ok ? data : null;
      } catch {
        return null;  // no connection
      }
    };
    const first = await load();
    if (first) show(first);
    else $('schedule').inert = true;  // nothing to edit yet: the poll below tries again
    $('schedule-add').addEventListener('click', () => {
      addSlot(newSlot()).querySelector('.slot-start').focus();
      refresh();
    });
    $('schedule').addEventListener('input', () => { report($('schedule'), '', ''); refresh(); });
    $('schedule').addEventListener('submit', event => { event.preventDefault(); save(); });
    // The status only: never what is being edited.
    if (!first) $('schedule-status').textContent = I18n.t('link.offline');
    const poll = async () => {
      const latest = await load();
      if (latest && !saved) {
        show(latest);
        $('schedule').inert = false;
      } else if (latest) {
        showStatus(latest);
      }
      setTimeout(poll, saved ? 30000 : 3000);
    };
    setTimeout(poll, saved ? 30000 : 3000);
  }

  return { init };
})();
