# Btelcon's site

A small Vite + React + TypeScript page, hosted on Vercel at https://btelcon-website.vercel.app (project `btelcon-website`, team `work-a277`).

```
npm install
npm run dev        # http://localhost:5173
npm run build      # type-checks, then writes dist/
vercel deploy --prod --scope work-a277
```

## The page

- `src/data.ts`: every number and sentence the page states (the benchmark figures, the caveats, the download files, the FAQ). The figures are those of
  `docs/vs-vanilla.md`, `docs/benchmarks/vs-vanilla.json` and `docs/performance.md`; change them together, and say what was and was not measured. There is no
  frame-rate comparison with vanilla, and the page says so. Desktop download names and sizes come from the Btelcon beta release (`REPO` is `BT-Studio-dev/Btelcon`); Windows and Android
  link to existing workflow artifact pages, whose ZIPs contain the executables/APKs, so a new build means checking those links here.
- `src/App.tsx`: navigation, the measured strip, the page order, the footer and the reveal-on-scroll observer.
- `src/MusicToggle.tsx`: an opt-in eight-minute (480 s) ambient piece synthesised in the browser with Web Audio — a slow modal chord progression, plucked notes and a little delay. No audio file, no autoplay. The nav button shows the time left in the current cycle; a small panel offers "Keep loop" (on by default, so the next cycle is scheduled ahead of the crossfade and the 8 minutes never hard-stop) and a volume slider starting at 70%. While it plays, the 4K light wallpaper becomes a faint fixed backdrop in every theme.
- `src/Hero.tsx`: the layered hero — the valley screenshot with pointer parallax, the game window over it, and the canvas of square flakes (off for
  `prefers-reduced-motion`).
- `src/sections/`: one file per block. `ui.tsx` and `icons.tsx` hold the shared pieces (section heads, buttons, bars, line icons).
- `src/styles.css`: all of the styling, as CSS variables. Dark is the default (night black `#08090b`, frost white `#ededed`, the red of the mark `#f0392f`); `src/ThemeToggle.tsx` switches between it, a light theme and a true-black OLED theme, saving the choice in `localStorage` (the inline script in `index.html` applies it before first paint).
  and gold only on annotations (section numbers, the `PREVIEW` flag, the `Latest` badge). Square corners, no shadows, no glass. Type is Geist and Geist Mono,
  loaded from `@fontsource-variable`; there are no animation libraries.
- `public/`: the Btelcon mark (`btelcon.png`, a copy of `launcher/assets/btelcon_icon.png`, used for the favicon and the brand in the nav and footer); the client's own `falcon.png` kept under its published name; `wallpaper-light-4k.jpg` (3840×2160 generated artwork, **not** a client screenshot — a faint light-theme hero backdrop, also linked as a 4K download in the footer); and four screenshots of the client itself.
- `vercel.json`: build settings and headers. In the Vercel project the root directory is `website`.
