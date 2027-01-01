import { useCallback, useEffect, useRef, useState } from 'react';
import { Music } from './icons';

// Eight minutes of ambient music, made with Web Audio at the moment the visitor asks for it. There is no audio file:
// a modal chord progression (30 s a chord) with a soft plucked note between the chords, a little delay for space,
// and a fade at each end. AudioContext is created on the click, so browsers allow it and nothing plays unasked.
const DURATION = 480;
const CHORD_SECONDS = 30;
const midi = (note: number) => 440 * Math.pow(2, (note - 69) / 12);
const PROGRESSION = [
  [57, 60, 64, 67], // Am7
  [53, 57, 60, 64], // Fmaj7
  [48, 55, 59, 64], // Cmaj7
  [55, 59, 62, 64], // G6
  [50, 57, 60, 65], // Dm7
  [52, 55, 59, 62], // Em7
  [53, 57, 60, 64], // Fmaj7
  [55, 59, 62, 64], // G6
];

const clock = (seconds: number) => {
  const m = Math.floor(seconds / 60);
  const s = seconds % 60;
  return `${m}:${String(s).padStart(2, '0')}`;
};

export function MusicToggle() {
  const [playing, setPlaying] = useState(false);
  const [remaining, setRemaining] = useState(DURATION);
  const context = useRef<AudioContext | null>(null);
  const oscillators = useRef<OscillatorNode[]>([]);
  const timer = useRef<number | null>(null);

  const stop = useCallback(() => {
    if (timer.current !== null) {
      clearInterval(timer.current);
      timer.current = null;
    }
    for (const osc of oscillators.current) {
      try {
        osc.stop();
      } catch {
        // Already stopped at the end of its scheduled envelope.
      }
    }
    oscillators.current = [];
    const ctx = context.current;
    context.current = null;
    if (ctx) void ctx.close().catch(() => {});
    setPlaying(false);
    setRemaining(DURATION);
  }, []);

  // Leaving the page must not leave an AudioContext running.
  useEffect(
    () => () => {
      if (timer.current !== null) clearInterval(timer.current);
      for (const osc of oscillators.current) {
        try {
          osc.stop();
        } catch {
          // As above.
        }
      }
      const ctx = context.current;
      if (ctx) void ctx.close().catch(() => {});
    },
    [],
  );

  const start = useCallback(async () => {
    if (context.current) return;
    let ctx: AudioContext;
    try {
      ctx = new AudioContext();
      await ctx.resume();
    } catch {
      return; // No Web Audio: the button just stays off.
    }
    context.current = ctx;
    const t0 = ctx.currentTime + 0.1;

    const master = ctx.createGain();
    master.gain.setValueAtTime(0.0001, t0);
    master.gain.linearRampToValueAtTime(0.5, t0 + 4);
    master.gain.setValueAtTime(0.5, t0 + DURATION - 8);
    master.gain.linearRampToValueAtTime(0.0001, t0 + DURATION);
    master.connect(ctx.destination);

    const delay = ctx.createDelay(1);
    delay.delayTime.value = 0.45;
    const feedback = ctx.createGain();
    feedback.gain.value = 0.22;
    const wet = ctx.createGain();
    wet.gain.value = 0.25;
    master.connect(delay);
    delay.connect(feedback);
    feedback.connect(delay);
    delay.connect(wet);
    wet.connect(ctx.destination);

    const track = (osc: OscillatorNode, at: number, end: number) => {
      oscillators.current.push(osc);
      osc.start(at);
      osc.stop(end);
    };

    for (let i = 0; i < DURATION / CHORD_SECONDS; i++) {
      const chord = PROGRESSION[i % PROGRESSION.length];
      const at = t0 + i * CHORD_SECONDS;
      const chordGain = ctx.createGain();
      chordGain.gain.setValueAtTime(0.0001, at);
      chordGain.gain.linearRampToValueAtTime(0.03 / chord.length, at + 7);
      chordGain.gain.linearRampToValueAtTime(0.0001, at + CHORD_SECONDS + 8);
      chordGain.connect(master);
      for (const [j, note] of chord.entries()) {
        const osc = ctx.createOscillator();
        osc.type = j % 2 ? 'sine' : 'triangle';
        osc.frequency.value = midi(note);
        osc.detune.value = j * 2 - 3;
        osc.connect(chordGain);
        track(osc, at, at + CHORD_SECONDS + 8);
      }
    }

    for (let at = t0 + 1; at < t0 + DURATION - 1; at += 2.5) {
      const chord = PROGRESSION[Math.floor((at - t0) / CHORD_SECONDS) % PROGRESSION.length];
      const note = chord[Math.floor((at - t0) / 2.5) % chord.length] + 12;
      const osc = ctx.createOscillator();
      osc.type = 'sine';
      osc.frequency.value = midi(note);
      const gain = ctx.createGain();
      gain.gain.setValueAtTime(0.0001, at);
      gain.gain.exponentialRampToValueAtTime(0.02, at + 0.04);
      gain.gain.exponentialRampToValueAtTime(0.0001, at + 2.2);
      osc.connect(gain);
      gain.connect(master);
      track(osc, at, at + 2.3);
    }

    setPlaying(true);
    setRemaining(DURATION);
    timer.current = window.setInterval(() => {
      const left = Math.min(DURATION, Math.max(0, Math.ceil(DURATION - (ctx.currentTime - t0))));
      setRemaining(left);
      if (left === 0) stop();
    }, 500);
  }, [stop]);

  const label = playing
    ? `Stop the music (${clock(remaining)} left of 8 minutes)`
    : 'Play 8 minutes of ambient music, with the light wallpaper as a backdrop';

  return (
    <>
      {playing ? <div className="music-cover" aria-hidden="true" /> : null}
      <button
        type="button"
        className="music-toggle"
        onClick={() => (playing ? stop() : void start())}
        aria-label={label}
        aria-pressed={playing}
        title={label}
      >
        <Music />
        <span>{playing ? clock(remaining) : 'Music'}</span>
      </button>
    </>
  );
}
