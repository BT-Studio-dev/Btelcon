import { useEffect, useRef, useState } from 'react';
import { InstancePage } from './components/InstancePage';
import { LogsPage } from './components/LogsPage';
import { ModsPage } from './components/ModsPage';
import { SettingsPage } from './components/SettingsPage';
import { Setup } from './components/Setup';
import { ResourcePacksPage } from './components/ResourcePacksPage';
import { SavesPage } from './components/SavesPage';
import { SearchByIdPage } from './components/SearchByIdPage';
import { ShadersPage } from './components/ShadersPage';
import { SignIn } from './components/SignIn';
import { Sidebar } from './components/Sidebar';
import type { Page } from './components/Sidebar';
import { TitleBar } from './components/TitleBar';
import { WelcomeTour } from './components/WelcomeTour';
import { useLauncher } from './hooks';
import { falconLogo } from './logo';

const pageFromHash = (): Page => {
  const hash = window.location.hash.replace('#', '');
  if (hash === 'settings' || hash === 'logs' || hash === 'mods' || hash === 'shaders' || hash === 'resourcepacks' || hash === 'worlds' || hash === 'searchid') return hash;
  return 'home';
};

export default function App() {
  const state = useLauncher();
  const [page, setPage] = useState<Page>(pageFromHash);
  // The first-run welcome tour (Zalith opens with one): shown until skipped or finished, then never again.
  const [tour, setTour] = useState(() => {
    try { return !window.localStorage.getItem('btelcon-tour-seen'); } catch { return false; }
  });
  const content = useRef<HTMLDivElement>(null);
  const phase = state?.phase ?? 'boot';
  const darkTheme = state?.settings.darkTheme;

  // The native state is authoritative once it arrives. The inline startup style covers the first frame; this also keeps
  // the choice in the WebView's storage when the page is reloaded.
  useEffect(() => {
    if (darkTheme === undefined) return;
    const root = document.documentElement;
    root.dataset.theme = darkTheme ? 'dark' : 'light';
    root.style.colorScheme = darkTheme ? 'dark' : 'light';
    try { window.localStorage.setItem('falcon-dark-theme', darkTheme ? '1' : '0'); } catch { /* storage can be disabled */ }
  }, [darkTheme]);

  // The color theme (Settings): one data-palette on <html>, mirrored in storage for the first frame.
  const palette = state?.settings.palette;
  useEffect(() => {
    if (!palette) return;
    document.documentElement.dataset.palette = palette;
    try { window.localStorage.setItem('falcon-palette', palette); } catch { /* storage can be disabled */ }
  }, [palette]);

  // Signing out (or in again) starts from the home page.
  useEffect(() => {
    if (phase === 'signin' || phase === 'setup') setPage('home');
  }, [phase]);

  // Each page starts at its top, like a new page.
  useEffect(() => {
    if (content.current) content.current.scrollTop = 0;
  }, [page]);

  if (!state || phase === 'boot') {
    return (
      <div className="app">
        <TitleBar />
        {/* Until the first state arrives (a few milliseconds): the same light window with the logo, so nothing flashes. */}
        <div className="boot">
          <img src={falconLogo} alt="" width={64} height={64} draggable={false} />
          <div className="boot-bar">
            <div />
          </div>
        </div>
      </div>
    );
  }

  if (phase === 'home') {
    return (
      <div className="app">
        <TitleBar />
        <div className="body">
          <Sidebar page={page} onPage={setPage} account={state.account} running={state.game.status === 'running'} />
          <div className="content" ref={content}>
            {page === 'home' && <InstancePage state={state} />}
            {page === 'mods' && <ModsPage state={state} />}
            {page === 'shaders' && <ShadersPage state={state} />}
            {page === 'resourcepacks' && <ResourcePacksPage state={state} />}
            {page === 'worlds' && <SavesPage state={state} />}
            {page === 'searchid' && <SearchByIdPage state={state} />}
            {page === 'logs' && <LogsPage state={state} />}
            {page === 'settings' && <SettingsPage state={state} />}
            {tour && (
              <WelcomeTour
                onDone={() => {
                  try { window.localStorage.setItem('btelcon-tour-seen', '1'); } catch { /* storage can be disabled */ }
                  setTour(false);
                }}
              />
            )}
          </div>
        </div>
      </div>
    );
  }

  return (
    <div className="app first-run">
      <TitleBar />
      {phase === 'setup' ? <Setup state={state} /> : <SignIn state={state} />}
    </div>
  );
}
