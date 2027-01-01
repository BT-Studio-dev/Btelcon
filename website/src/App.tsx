import { DOCS, LICENSE, README, REPO, VERSION, downloadUrl, downloads, memory, memoryRatio, platforms, startup } from './data';
import { Download, GitHub } from './icons';
import { Hero } from './Hero';
import { MusicToggle } from './MusicToggle';
import { Client } from './sections/Client';
import { DownloadBand } from './sections/Download';
import { Features } from './sections/Features';
import { Faq, Start, Status } from './sections/Info';
import { Performance } from './sections/Performance';
import { Releases } from './sections/Releases';
import { ThemeToggle } from './ThemeToggle';
import { Screens } from './sections/Screens';

const win = downloads[0];

function Nav() {
  return (
    <header className="nav">
      <div className="container nav-inner">
        <a className="brand" href="#top" aria-label="Btelcon, back to the top">
          <img src="/btelcon.png" alt="" width="24" height="24" />
          <span>Btelcon</span>
        </a>

        <nav className="nav-links" aria-label="Sections">
          <a href="#client">Client</a>
          <a href="#features">Features</a>
          <a href="#screens">Screenshots</a>
          <a href="#performance">Performance</a>
          <a href="#releases">Releases</a>
          <a href="#faq">FAQ</a>
        </nav>

        <div className="nav-actions">
          <MusicToggle />
          <ThemeToggle />
          <a className="nav-gh" href={REPO} target="_blank" rel="noreferrer" aria-label="Btelcon on GitHub">
            <GitHub />
          </a>
          <a className="btn btn-primary btn-sm" href={downloadUrl(win.file, win.url)} download={win.url ? undefined : true}>
            <Download />
            Download
          </a>
        </div>
      </div>
    </header>
  );
}

// The four numbers the page leads with, each one also explained in its section.
function Facts() {
  const cells = [
    { value: startup.falconFirst.seconds.toFixed(1) + ' s', text: 'from launch to a new world, first start' },
    { value: String(memory.falcon.mb) + ' MB', text: 'memory once the world is ready' },
    { value: memoryRatio.toFixed(1) + '×', text: 'less memory than the Java client' },
    { value: '0', text: 'Java runtimes needed' },
  ];
  return (
    <section className="facts-band" aria-label="Measured performance">
      <div className="container facts-grid">
        {cells.map((c) => (
          <div className="fact" key={c.text}>
            <span className="fact-value mono">{c.value}</span>
            <span className="fact-text">{c.text}</span>
          </div>
        ))}
      </div>
    </section>
  );
}

function Footer() {
  return (
    <footer className="footer">
      <div className="container footer-grid">
        <div className="footer-brand">
          <a className="brand" href="#top">
            <img src="/btelcon.png" alt="" width="24" height="24" />
            <span>Btelcon</span>
          </a>
          <p>A Minecraft: Java Edition 26.4 client for {platforms.join(', ')}, rebuilt in C++, with its source on GitHub.</p>
          <p className="mono dim">
            v{VERSION} · {LICENSE}
          </p>
        </div>

        <nav className="footer-col" aria-label="Project">
          <h3>Project</h3>
          <a href={REPO} target="_blank" rel="noreferrer">
            Source
          </a>
          <a href={`${REPO}/releases`} target="_blank" rel="noreferrer">
            Releases
          </a>
          <a href={`${README}`} target="_blank" rel="noreferrer">
            README
          </a>
          <a href={`${DOCS}/LICENSE`} target="_blank" rel="noreferrer">
            Licence
          </a>
          <a href="/wallpaper-light-4k.jpg" download>
            Light wallpaper (4K)
          </a>
        </nav>

        <nav className="footer-col" aria-label="Documentation">
          <h3>Documentation</h3>
          <a href={`${DOCS}/docs/performance.md`} target="_blank" rel="noreferrer">
            Performance
          </a>
          <a href={`${DOCS}/docs/vs-vanilla.md`} target="_blank" rel="noreferrer">
            Against vanilla
          </a>
          <a href={`${DOCS}/docs/RENDERING.md`} target="_blank" rel="noreferrer">
            Rendering
          </a>
          <a href={`${DOCS}/docs/GAMEPLAY.md`} target="_blank" rel="noreferrer">
            Gameplay
          </a>
        </nav>

        <div className="footer-col">
          <h3>Legal</h3>
          <span>Independent project, not approved by Mojang or Microsoft.</span>
          <span>Minecraft is a trademark of Mojang Synergies AB.</span>
          <span>Contains no Minecraft assets, code or data.</span>
        </div>
      </div>

      <div className="container footer-bottom">
        <span>Measurements on this page were made on one Windows PC; the notes say what they do not show.</span>
        <a href="#top">Back to top</a>
      </div>
    </footer>
  );
}

export default function App() {
  return (
    <>
      <a className="skip" href="#client">
        Skip to content
      </a>
      <Nav />
      <main>
        <Hero />
        <Facts />
        <Client />
        <Features />
        <Screens />
        <Performance />
        <Releases />
        <Start />
        <Status />
        <Faq />
        <DownloadBand />
      </main>
      <Footer />
    </>
  );
}
