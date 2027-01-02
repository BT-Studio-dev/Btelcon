import { REPO, VERSION, downloadUrl, downloads } from './data';
import { Download, GitHub } from './icons';
import { Btn } from './ui';

export function Hero() {
  const win = downloads.find((d) => d.id === 'windows')!;

  return (
    <section className="hero" id="top">
      <div className="container">
        <p className="hero-kicker mono">Minecraft: Java Edition 26.4 client · v{VERSION}</p>
        <h1 className="hero-title">
          The Minecraft client,
          <br />
          rebuilt in C++.
        </h1>
        <div className="hero-row">
          <p className="hero-lead">
            A native client and its own launcher. No Java, the game’s own menus, and a world ready in seconds. It reads the copy of the game you own, and it is open
            source.
          </p>
          <div className="hero-actions">
            <Btn href={downloadUrl(win.file, win.url)} download={win.url ? undefined : true}>
              <Download />
              Download for Windows
            </Btn>
            <Btn href="#download" variant="ghost">
              All downloads
            </Btn>
          </div>
        </div>
        <p className="hero-meta mono">
          <span>{win.size ?? win.format}</span>
          <span aria-hidden="true">/</span>
          <span>Windows, Linux, macOS &amp; Android</span>
          <span aria-hidden="true">/</span>
          <a href={REPO} target="_blank" rel="noreferrer" className="meta-link">
            <GitHub />
            Source available
          </a>
        </p>

        <figure className="window">
          <div className="window-bar mono">
            <span>btelcon</span>
            <span>singleplayer · render distance 14</span>
          </div>
          <img src="/world.jpg" alt="A snowy hill above a lake, rendered by Btelcon" width="1280" height="720" fetchPriority="high" />
        </figure>
      </div>
    </section>
  );
}
