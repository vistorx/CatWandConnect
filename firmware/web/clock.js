// The Robot clock (docs/adr/0013): every page load sends the browser's time,
// its time zone's name, UTC offset now and offsets for the years to come
// (docs/adr/0017), so the Schedule stays right across summer-time changes.
// The robot has no other clock besides Home Assistant's Native integration,
// and never asks the internet.
const RobotTime = (() => {
  const STEP = 4 * 7 * 86400;  // shorter than any stay at an offset (Morocco's Ramadan: 5 weeks)
  const GRAIN = 900;            // zones change on a quarter of an hour
  const MAX_OFFSETS = 12;  // the robot's ZoneOffsets::kMax

  // The zone's UTC offset at `epochS`, in minutes.
  function offsetAt(format, epochS) {
    const p = Object.fromEntries(format.formatToParts(epochS * 1000).map(({ type, value }) => [type, Number(value)]));
    return Math.round((Date.UTC(p.year, p.month - 1, p.day, p.hour % 24, p.minute, p.second) / 1000 - epochS) / 60);
  }

  // [[from, offset], ...]: the zone's offsets from last week on, up to 6
  // years, as the browser's own time zone data has them.
  function offsets(zone, nowS = Math.floor(Date.now() / 1000)) {
    const format = new Intl.DateTimeFormat('en-US', { timeZone: zone, hourCycle: 'h23', year: 'numeric',
      month: 'numeric', day: 'numeric', hour: 'numeric', minute: 'numeric', second: 'numeric' });
    let at = Math.floor(nowS / GRAIN) * GRAIN - 7 * 86400;
    const list = [[at, offsetAt(format, at)]];
    for (const end = nowS + 6 * 365 * 86400; at < end && list.length < MAX_OFFSETS; at += STEP) {
      const before = list[list.length - 1][1];
      if (offsetAt(format, at + STEP) === before) continue;
      let low = at;  // still the old offset
      let high = at + STEP;
      while (high - low > GRAIN) {
        const middle = low + Math.floor((high - low) / GRAIN / 2) * GRAIN;
        if (offsetAt(format, middle) === before) low = middle; else high = middle;
      }
      list.push([high, offsetAt(format, high)]);
    }
    return list;
  }

  // "today 18:00", "tomorrow 07:30", "Saturday 10:00"; needs I18n loaded.
  function when(epochS, zone) {
    const lang = document.documentElement.lang;
    try {
      if (zone) new Intl.DateTimeFormat(lang, { timeZone: zone });
    } catch {
      zone = '';  // unknown to this browser: its own zone
    }
    const date = new Date(epochS * 1000);
    const options = zone ? { timeZone: zone } : {};
    const time = date.toLocaleTimeString(lang, { ...options, hour: '2-digit', minute: '2-digit', hourCycle: 'h23' });
    const dayOf = d => {
      const p = Object.fromEntries(new Intl.DateTimeFormat('en-US', { ...options, year: 'numeric', month: 'numeric', day: 'numeric' })
        .formatToParts(d).map(({ type, value }) => [type, Number(value)]));
      return Date.UTC(p.year, p.month - 1, p.day) / 86400000;
    };
    const days = dayOf(date) - dayOf(new Date());
    if (days === 0) return I18n.t('schedule.today', { time });
    if (days === 1) return I18n.t('schedule.tomorrow', { time });
    const day = date.toLocaleDateString(lang, days < 7 ? { ...options, weekday: 'long' }
      : { ...options, weekday: 'long', day: 'numeric', month: 'long' });
    return `${day} ${time}`;
  }

  let zone = '';
  try {
    zone = Intl.DateTimeFormat().resolvedOptions().timeZone || '';
  } catch { /* old browser: the offset now has to do */ }

  // Resolves once the robot has the time, or can't be told.
  function send() {
    const now = new Date();
    const body = { epochMs: now.getTime(), offset: -now.getTimezoneOffset(), zone };
    try {
      if (zone) body.offsets = offsets(zone);
    } catch { /* same */ }
    return fetch('/api/time', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }).catch(() => {});  // older firmware or no connection: nothing to do
  }

  return { zone, offsets, when, send, sent: send() };
})();
