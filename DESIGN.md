# Falcon Launcher — Design

<!-- impeccable:design-schema 1 -->

Crimson-and-light Modrinth-App shell for the Falcon Launcher (React 18 + plain CSS, single-file build, 1100 × 700 frameless WebView window). Flat surfaces only: no gradients, glows, slogans or marketing copy.

## Tokens

| Role | Token | Value |
| --- | --- | --- |
| App ground | `--bg` | `#f7f4f5` |
| Title bar / sidebar rail | `--rail` | `#eee7e9` |
| Panel (cards) | `--panel` | `#ffffff` |
| Raised control | `--panel-2` | `#f3edef` |
| Raised hover | `--panel-3` | `#e9dfe2` |
| Inset (inputs, log, bar track) | `--inset` | `#faf7f8` |
| Hairline border | `--line` / `--line-2` / `--line-3` | `rgba(143,26,38,.14/.24/.38)` |
| Text | `--text` | `#2b1519` |
| Secondary text | `--text-2` | `#5f4046` |
| Muted text (≥4.5:1 on panel and rail) | `--muted` | `#785a61` |
| Crimson surface (hero, page heads, auth banners) | `--crimson` | `#8f1a26` |
| Crimson deep (chips, status pill) | `--crimson-deep` | `#74121c` (pill `#78131f`) |
| Brand accent (text/icons) | `--brand` | `#d92b39` |
| Primary red button | `--brand-btn` | `#c92534`, hover `#b91f2d`, ink `#fff` |
| Soft brand surface | `--brand-soft` | `rgba(217,43,57,.12)` |
| Active nav pill | — | surface `#f8e2e5`, text `#b42332` |
| Status green / amber / error | `--green` / `--amber` / `--red` | `#18794e` / `#8a5300` / `#b42332` |

Radii: 14 px hero/auth banners, 12 px cards/lists/heads, 10 px popover/inset buttons, 9 px nav/controls, 999 px pills/chips/bars.
Type: `Segoe UI Variable Display` for h1, `Segoe UI Variable Text` for UI, `Cascadia Mono` for paths and logs. h1 25 px (hero 32 px) / 760–800; h2 15 px / 700; body 13.5–14 px; micro 11–12.5 px.

## Shell

- **Title bar** (44 px, rail colour): drag strip + minimise/close; no brand (the sidebar owns it).
- **Sidebar** (232 px): Falcon mark + wordmark; Home, Mods, Shaders, Logs; Settings and the account button pinned to the bottom above a hairline. Active item is a filled light-red pill with dark-red text. Collapses to a 68 px icon rail at ≤920 px.
- **Content**: scrolls independently; page max-width 1120 px (Settings 780 px), padding 24/28 px.

## Pages

- **Home** — solid crimson hero (Falcon tile on a light tile, name + version chip, Java version · status pill, light Play/Install & play button + folder button) above a two-column overview: Game files (status, version, path, open/copy) and About on the left; Account on the right. Install progress and errors sit above the cards.
- **Mods / Shaders / Logs / Settings** — each opens with the slim crimson `.page-head` band (title + one-line factual subtitle, optional on-crimson action button). Mods: search + loader select toolbar, Modrinth note, list of project rows with icon, title/author, description, downloads + chips, Install/Installed action and a separate JVM runtime-support notice. Shaders: segmented Installed/Modrinth control, list of packs with Enable/Remove. Logs: toolbar + monospace log view on inset. Settings: General/Files/Account/About cards with switches (checked = brand red).
- **Sign-in / Setup** — centred card with a crimson banner holding the logo tile and heading; white Microsoft button and a local-name **Play offline** form; progress bar and step list for setup. **Boot** — logo tile + crimson sliding bar on the ground colour.

## States

Focus ring `2px #b42332` offset 2 px; hover raises panels one step; disabled 55% opacity; installed buttons green on light green; error admonitions use light red tints, runtime-support warnings use light amber tints; empty lists are a dashed `.list-status` row. Motion: 120–250 ms transitions, spin/slide/pulse; reduced-motion disables all.
