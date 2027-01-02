import { useState } from 'react';
import { Theme } from './icons';

// Three flat palettes, all defined by variable overrides in styles.css. Dark is the default; the choice is kept in
// localStorage so the inline script in index.html can apply it before the first paint.
const themes = [
  { id: 'dark', label: 'Dark', scheme: 'dark', color: '#08090b' },
  { id: 'light', label: 'Light', scheme: 'light', color: '#f7f8fa' },
  { id: 'oled', label: 'OLED', scheme: 'dark', color: '#000000' },
] as const;

type ThemeId = (typeof themes)[number]['id'];

const isThemeId = (value: string | null): value is ThemeId => themes.some((t) => t.id === value);

function applyTheme(id: ThemeId) {
  const theme = themes.find((t) => t.id === id)!;
  document.documentElement.dataset.theme = id;
  document.querySelector('meta[name="theme-color"]')?.setAttribute('content', theme.color);
  document.querySelector('meta[name="color-scheme"]')?.setAttribute('content', theme.scheme);
  try {
    localStorage.setItem('btelcon-theme', id);
  } catch {
    // Private browsing can deny storage; the theme still applies for this page.
  }
}

export function ThemeToggle() {
  const initial = document.documentElement.dataset.theme ?? null;
  const [current, setCurrent] = useState<ThemeId>(isThemeId(initial) ? initial : 'dark');
  const index = themes.findIndex((t) => t.id === current);
  const next = themes[(index + 1) % themes.length];
  const label = `Theme: ${themes[index].label}. Switch to ${next.label}`;

  return (
    <button
      type="button"
      className="theme-toggle"
      onClick={() => {
        applyTheme(next.id);
        setCurrent(next.id);
      }}
      aria-label={label}
      title={label}
    >
      <Theme />
      <span>{themes[index].label}</span>
    </button>
  );
}
