import { useCallback, useEffect, useRef, useState } from 'react';
import { Music } from './icons';

// An eight-minute ambient piece made with Web Audio when the visitor asks for it: a modal chord progression
// (30 s a chord), a soft plucked note between the chords and a little delay for space. With "Keep loop" on, the
// next cycle is scheduled before the current one ends, so the pad crossfade carries straight across 8:00.
// There is no audio file and no autoplay; the AudioContext exists only from the click until it is stopped.
const DURATION = 480;
const CHORD_SECONDS = 30;
const PLUCK_SECONDS = 2.5;
const LOOKAHEAD = 20; // seconds of music scheduled ahead of the audio clock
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

type Engine = {
  ctx: AudioContext;
  master: GainNode;
  oscillators: OscillatorNode[];
  timer: number;
  t0: number;
  nextChord: number;
  chordIndex: number;
  nextPluck: number;
};

export function MusicToggle() {
  const [playing, setPlaying] = useState(false);
  const [remaining, setRemaining] = useState(DURATION);
  const [loop, setLoop] = useState(true);
  const [volume, setVolume] = useState(70);
  const engine = useRef<Engine | null>(null);
  const loopRef = useRef(loop);
  loopRef.current = loop;
  const volumeRef = useRef(volume);
  volumeRef.current = volume;

  const stop = useCallback(() => {
    const e = engine.current;
    engine.current = null;
    if (!e) return;
    clearInterval(e.timer);
    const now = e.ctx.currentTime;
    e.master.gain.cancelScheduledValues(now);
    e.master.gain.setValueAtTime(e.master.gain.value, now);
    e.master.gain.linearRampToValueAtTime(0.0001, now + 0.3);
    for (const osc of e.oscillators) {
      try {
        osc.stop(now + 0.35);
      } catch {
        // Already stopped at the end of its envelope.
      }
    }
    window.setTimeout(() => void e.ctx.close().catch(() => {}), 400);
    setPlaying(false);
    setRemaining(DURATION);
  }, []);

  // Leaving the page must not leave an AudioContext running.
  useEffect(
    () => () => {
      const e = engine.current;
      if (!e) return;
      clearInterval(e.timer);
      for (const osc of e.oscillators) {
        try {
          osc.stop();
        } catch {
          // As above.
        }
      }
      void e.ctx.close().catch(() => {});
    },
    [],
  );

  const start = useCallback(async () => {
    if (engine.current) return;
    let ctx: AudioContext;
    try {
      ctx = new AudioContext();
      await ctx.resume();
    } catch {
      return; // No Web Audio: the button just stays off.
    }

    const master = ctx.createGain();
    master.gain.setValueAtTime(0.0001, ctx.currentTime);
    master.gain.linearRampToValueAtTime(volumeRef.current / 100, ctx.currentTime + 3);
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

    const t0 = ctx.currentTime + 0.1;
    const e: Engine = {
      ctx,
      master,
      oscillators: [],
      timer: 0,
      t0,
      nextChord: t0,
      chordIndex: 0,
      nextPluck: t0 + 1,
    };
    engine.current = e;

    const track = (osc: OscillatorNode, at: number, end: number) => {
      e.oscillators.push(osc);
      // A loop can run for hours: drop finished voices rather than holding them all.
      osc.onended = () => {
        const i = e.oscillators.indexOf(osc);
        if (i >= 0) e.oscillators.splice(i, 1);
      };
      osc.start(at);
      osc.stop(end);
    };

    const schedule = () => {
      const horizon = Math.min(
        ctx.currentTime + LOOKAHEAD,
        loopRef.current ? Infinity : t0 + DURATION,
      );
      while (e.nextChord < horizon) {
        const chord = PROGRESSION[e.chordIndex % PROGRESSION.length];
        const at = e.nextChord;
        const chordGain = ctx.createGain();
        chordGain.gain.setValueAtTime(0.0001, at);
        chordGain.gain.linearRampToValueAtTime(0.12 / chord.length, at + 7);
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
        e.chordIndex += 1;
        e.nextChord += CHORD_SECONDS;
      }
      while (e.nextPluck < horizon) {
        const cycleTime = (e.nextPluck - t0) % DURATION;
        const chord = PROGRESSION[Math.floor(cycleTime / CHORD_SECONDS) % PROGRESSION.length];
        const note = chord[Math.floor(cycleTime / PLUCK_SECONDS) % chord.length] + 12;
        const at = e.nextPluck;
        const osc = ctx.createOscillator();
        osc.type = 'sine';
        osc.frequency.value = midi(note);
        const gain = ctx.createGain();
        gain.gain.setValueAtTime(0.0001, at);
        gain.gain.exponentialRampToValueAtTime(0.06, at + 0.04);
        gain.gain.exponentialRampToValueAtTime(0.0001, at + 2.2);
        osc.connect(gain);
        gain.connect(master);
        track(osc, at, at + 2.3);
        e.nextPluck += PLUCK_SECONDS;
      }
    };

    schedule();
    setPlaying(true);
    setRemaining(DURATION);
    e.timer = window.setInterval(() => {
      const elapsed = ctx.currentTime - t0;
      if (!loopRef.current && elapsed >= DURATION) {
        stop();
        return;
      }
      const cycle = elapsed >= 0 ? elapsed % DURATION : 0;
      setRemaining(Math.ceil(DURATION - cycle));
      schedule();
    }, 1000);
  }, [stop]);

  const changeVolume = (value: number) => {
    setVolume(value);
    const e = engine.current;
    if (e) e.master.gain.setTargetAtTime(value / 100, e.ctx.currentTime, 0.05);
  };

  const label = playing
    ? `Stop the music (${clock(remaining)} left in this 8-minute cycle)`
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
      {playing ? (
        <div className="music-panel" role="group" aria-label="Music controls">
          <span className="mono music-panel-title">Ambient · 8 min</span>
          <button
            type="button"
            className="loop-toggle"
            onClick={() => setLoop((on) => !on)}
            aria-pressed={loop}
            title={loop ? 'Keep loop is on' : 'Keep loop is off'}
          >
            <span aria-hidden="true">↻</span> Keep loop: {loop ? 'on' : 'off'}
          </button>
          <label className="music-volume-label">
            <span>Volume</span>
            <input
              className="music-volume"
              type="range"
              min="0"
              max="100"
              step="5"
              value={volume}
              onChange={(event) => changeVolume(Number(event.target.value))}
              aria-label={`Music volume ${volume}%`}
            />
            <span className="mono">{volume}%</span>
          </label>
        </div>
      ) : null}
    </>
  );
}
