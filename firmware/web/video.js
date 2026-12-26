// The image of an RTSP camera (camera.js): the robot passes the camera's H.264
// on as a live MP4 (GET /api/camera/stream), which this feeds to a <video>
// through Media Source Extensions, or ManagedMediaSource on iPhones (iOS 17.1
// and later). It stays close to the live image: a late one is skipped, not
// caught up with.
const LiveVideo = (() => {
  const Source = window.MediaSource || window.ManagedMediaSource;
  const LATE_S = 1.5;      // further behind than that: jump
  const HURRY_S = 0.7;     // further than that: play a bit faster
  const SCARCE_S = 0.12;   // closer than that: play a bit slower, or it stops at every late image
  const MARGIN_S = 0.3;    // where a jump lands, before the newest image
  const FORGET_S = 40;     // seen images are dropped from memory past that…
  const KEEP_S = 25;       // …down to that (never what the current image is made from)
  const MAX_WAITING = 16 * 1024 * 1024;  // bytes the browser hasn't taken

  const TAPS = ['pointerup', 'click'];   // what browsers count as a tap to play

  const supported = type => !!Source && Source.isTypeSupported(type);

  // `shown(width, height)`: the image moves. `blocked(yes)`: the browser wants
  // a tap before it plays (an iPhone saving its battery, for example).
  // `failed()`: start over.
  function open(video, type, { shown, blocked, failed }) {
    const source = new Source();
    const url = URL.createObjectURL(source);
    let buffer = null;
    let waiting = [];
    let size = 0;
    let time = -1;
    let closed = false;

    function giveUp() {
      if (!closed) failed();
    }

    function play() {
      video.play().then(() => { if (!closed) blocked(false); }, error => {
        if (!closed && error.name === 'NotAllowedError') blocked(true);
      });
    }
    const tapped = () => { if (video.paused) play(); };

    function keepUp() {
      const ranges = buffer.buffered;
      if (!ranges.length) return;
      const start = ranges.start(ranges.length - 1);
      const end = ranges.end(ranges.length - 1);
      const late = end - video.currentTime;
      if (video.currentTime < start || late > LATE_S) video.currentTime = Math.max(start, end - MARGIN_S);
      video.playbackRate = late > HURRY_S ? 1.1 : late < SCARCE_S ? 0.9 : 1;
    }

    // One append or removal at a time, as the browser asks.
    function next() {
      if (closed || !buffer || buffer.updating) return;
      try {
        if (video.error) return giveUp();
        keepUp();
        const ranges = buffer.buffered;
        if (ranges.length && video.currentTime - ranges.start(0) > FORGET_S) {
          return buffer.remove(0, video.currentTime - KEEP_S);
        }
        if (!waiting.length) return;
        const bytes = new Uint8Array(size);
        let at = 0;
        for (const chunk of waiting) {
          bytes.set(chunk, at);
          at += chunk.length;
        }
        buffer.appendBuffer(bytes);
        waiting = [];
        size = 0;
      } catch {
        giveUp();
      }
    }

    function onTime() {
      // While paused, only a jump moves the time.
      if (closed || video.paused || video.currentTime === time || !video.videoWidth) return;
      time = video.currentTime;
      shown(video.videoWidth, video.videoHeight);
    }

    source.addEventListener('sourceopen', () => {
      if (closed) return;
      try {
        buffer = source.addSourceBuffer(type);
      } catch {
        return giveUp();
      }
      buffer.addEventListener('updateend', next);
      next();
    }, { once: true });
    video.addEventListener('timeupdate', onTime);
    video.addEventListener('error', giveUp);
    for (const tap of TAPS) document.addEventListener(tap, tapped, true);
    video.muted = true;
    video.disableRemotePlayback = true;  // ManagedMediaSource doesn't open without it
    video.src = url;
    play();

    return {
      push(chunk) {
        waiting.push(chunk);
        size += chunk.length;
        if (size > MAX_WAITING) return giveUp();
        next();
      },
      close() {
        closed = true;
        waiting = [];
        video.removeEventListener('timeupdate', onTime);
        video.removeEventListener('error', giveUp);
        for (const tap of TAPS) document.removeEventListener(tap, tapped, true);
        video.removeAttribute('src');
        video.load();
        URL.revokeObjectURL(url);
      },
    };
  }

  return { supported, open };
})();
