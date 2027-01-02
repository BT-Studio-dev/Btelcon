import { useState } from 'react';
import { Box, Download, Globe, Layers, Play, Search, Sparkles, User, Gear } from '../icons';

interface Step {
  title: string;
  body: string;
  icon: React.ReactNode;
}

const steps: Step[] = [
  {
    title: 'Welcome to Btelcon',
    body: 'A Minecraft launcher with Modrinth built in. This short tour shows where everything lives — tap anywhere to skip it.',
    icon: <Play size={26} />,
  },
  {
    title: 'Sign in or play offline',
    body: 'Use your Microsoft account at the bottom of the sidebar, or just create an offline profile and play. Your profile is remembered on this device.',
    icon: <User size={26} />,
  },
  {
    title: 'Install mods, packs and worlds',
    body: 'The Mods, Resource Packs, Shaders and Saves pages search Modrinth for your game version. Filter by version and sort by downloads, newest or updated.',
    icon: <Download size={26} />,
  },
  {
    title: 'Know an ID?',
    body: 'Search by ID opens any Modrinth project — mod, pack, shader or world — from its id or slug, no browsing needed.',
    icon: <Search size={26} />,
  },
  {
    title: 'Make it yours',
    body: 'Settings holds the color theme and dark mode. On touch screens the game itself has a control-layout editor in its options.',
    icon: <Gear size={26} />,
  },
];

/** The first-run welcome tour: a short overlay walkthrough, shown once (Zalith-style). */
export function WelcomeTour({ onDone }: { onDone: () => void }) {
  const [index, setIndex] = useState(0);
  const step = steps[index];
  const last = index === steps.length - 1;

  const next = () => {
    if (last) onDone();
    else setIndex(index + 1);
  };

  return (
    <div className="tour-backdrop" onClick={onDone} role="dialog" aria-modal="true" aria-label="Welcome tour">
      <div
        className="tour-card"
        onClick={(event) => {
          event.stopPropagation();
          next();
        }}
      >
        <div className="tour-icon" aria-hidden="true">
          {step.icon}
        </div>
        <h2>{step.title}</h2>
        <p>{step.body}</p>
        <div className="tour-foot">
          <div className="tour-dots" aria-hidden="true">
            {steps.map((s, i) => (
              <span key={s.title} className={`tour-dot ${i === index ? 'active' : ''}`} />
            ))}
          </div>
          <div className="tour-actions">
            <button
              className="btn small"
              onClick={(event) => {
                event.stopPropagation();
                onDone();
              }}
            >
              Skip
            </button>
            <button
              className="btn small brand"
              onClick={(event) => {
                event.stopPropagation();
                next();
              }}
            >
              {last ? 'Start' : 'Next'}
            </button>
          </div>
        </div>
        <div className="tour-row" aria-hidden="true">
          <span className="tour-mini">
            <Box size={13} /> Mods
          </span>
          <span className="tour-mini">
            <Layers size={13} /> Packs
          </span>
          <span className="tour-mini">
            <Sparkles size={13} /> Shaders
          </span>
          <span className="tour-mini">
            <Globe size={13} /> Saves
          </span>
        </div>
      </div>
    </div>
  );
}
