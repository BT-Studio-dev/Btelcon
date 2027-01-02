import { useCallback, useEffect, useRef, useState } from 'react';
import { call } from '../bridge';
import { formatCount } from '../format';
import { Box, Check, Download, Folder, Search, ShieldAlert, Spinner } from '../icons';
import type { LauncherState, ModHit, ModSearchResult } from '../types';
import { ErrorCard } from './ErrorCard';

const loaders = [
  { value: '', label: 'Any loader' },
  { value: 'fabric', label: 'Fabric' },
  { value: 'neoforge', label: 'NeoForge' },
  { value: 'forge', label: 'Forge' },
  { value: 'quilt', label: 'Quilt' },
];

const sorts = [
  { value: '', label: 'Sort: best match' },
  { value: 'downloads', label: 'Sort: most downloads' },
  { value: 'follows', label: 'Sort: most followers' },
  { value: 'newest', label: 'Sort: newest' },
  { value: 'updated', label: 'Sort: recently updated' },
];

function ModCard({ hit, state, onInstall, failure, pending }: { hit: ModHit; state: LauncherState; onInstall: (hit: ModHit) => void; failure?: string; pending?: boolean }) {
  const installed = state.mods.installed[hit.projectId];
  const busy = pending || state.mods.busy[hit.projectId];
  return (
    <li className="mod">
      {hit.icon ? (
        <img className="mod-icon" src={hit.icon} alt="" width={64} height={64} draggable={false} />
      ) : (
        <span className="mod-icon placeholder" aria-hidden="true">
          <Box size={26} />
        </span>
      )}
      <div className="mod-text">
        <div className="mod-head">
          <span className="mod-title">{hit.title}</span>
          {hit.author && <span className="mod-author">by {hit.author}</span>}
        </div>
        <p className="mod-desc">{hit.description}</p>
        <div className="mod-meta">
          <span>
            <Download size={13} /> {formatCount(hit.downloads)} downloads
          </span>
          {hit.categories.slice(0, 4).map((category) => (
            <span className="chip" key={category}>
              {category}
            </span>
          ))}
        </div>
        {failure && <div className="mod-error">{failure}</div>}
      </div>
      <div className="mod-action">
        {busy ? (
          <button className="btn small" disabled title={typeof busy === 'string' ? busy : 'Installing…'}>
            <Spinner size={14} /> Installing
          </button>
        ) : installed ? (
          <button className="btn small installed" disabled title={`${installed.file}`}>
            <Check size={14} /> Installed
          </button>
        ) : (
          <button className="btn small brand" onClick={() => onInstall(hit)}>
            <Download size={14} /> Install
          </button>
        )}
        {installed && !busy && <span className="mod-version">{installed.version}</span>}
      </div>
    </li>
  );
}

/** Modrinth downloads are allowed; runtime support is a separate JVM decision, not an installation block. */
function JavaModNotice() {
  return (
    <div className="admonition warn" role="note">
      <span className="admonition-icon">
        <ShieldAlert size={20} />
      </span>
      <div className="admonition-body">
        <div className="admonition-title">Java JAR downloads are allowed</div>
        <p>
          Modrinth results, including <strong>Sodium</strong>, <strong>Lithium</strong>, <strong>Iris</strong> and <strong>FerriteCore</strong>, can be downloaded and saved. Btelcon New’s JVM runs supported Fabric and Quilt start-up code; optimization mods that replace its renderer or chunk code are listed but not started.
        </p>
      </div>
    </div>
  );
}

/** The Mods page: search Modrinth for mods of this game version and install their .jar into Btelcon New's mods folder. */
export function ModsPage({ state }: { state: LauncherState }) {
  const [text, setText] = useState('');
  const [loader, setLoader] = useState('');
  const [version, setVersion] = useState(state.mods.gameVersion);
  const [sort, setSort] = useState('');
  const [hits, setHits] = useState<ModHit[]>([]);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<{ code?: string; message?: string } | null>(null);
  const [failures, setFailures] = useState<Record<string, string>>({});
  const [pending, setPending] = useState<Record<string, boolean>>({});
  const latest = useRef(0);

  const search = useCallback((query: string, loaderValue: string, offset: number, gameVersionValue: string, sortValue: string) => {
    const mine = ++latest.current;
    setLoading(true);
    setError(null);
    // A request that never answers must not hold the spinner for ever: the native side bounds it too, but this says so sooner and lets the player retry.
    const gaveUp = window.setTimeout(() => {
      if (mine !== latest.current) return;
      setLoading(false);
      setError({ code: 'network', message: 'The search took too long. Check your connection and try again.' });
    }, 45000);
    call<ModSearchResult>('searchMods', { query, loader: loaderValue, offset, gameVersion: gameVersionValue, sort: sortValue })
      .then((result) => {
        window.clearTimeout(gaveUp);
        if (mine !== latest.current || result.superseded) return;
        setHits((previous) => (offset === 0 ? result.hits : [...previous, ...result.hits]));
        setTotal(result.total);
        setLoading(false);
      })
      .catch((reason: Error & { code?: string }) => {
        window.clearTimeout(gaveUp);
        if (mine !== latest.current) return;
        setError({ code: 'network', message: reason.message });
        setLoading(false);
      });
  }, []);

  // The first look is the most downloaded mods; after that a search runs when the player stops typing (or changes the loader).
  useEffect(() => {
    const timer = window.setTimeout(() => search(text.trim(), loader, 0, version, sort), text === '' ? 0 : 350);
    return () => window.clearTimeout(timer);
  }, [text, loader, version, sort, search]);

  const install = (hit: ModHit) => {
    // Mark it before the native side answers, so a second click cannot produce "already being installed".
    if (pending[hit.projectId] || state.mods.busy[hit.projectId]) return;
    setFailures((previous) => {
      const rest = { ...previous };
      delete rest[hit.projectId];
      return rest;
    });
    setPending((previous) => ({ ...previous, [hit.projectId]: true }));
    const clear = () =>
      setPending((previous) => {
        const rest = { ...previous };
        delete rest[hit.projectId];
        return rest;
      });
    call('installMod', { projectId: hit.projectId, title: hit.title, loader })
      .then(clear)
      .catch((reason: Error) => {
        clear();
        setFailures((previous) => ({ ...previous, [hit.projectId]: reason.message }));
      });
  };

  const more = hits.length < total;
  return (
    <div className="page">
      <header className="page-head">
        <div>
          <h1>Mods</h1>
          <p>Browse Modrinth for mods of Minecraft {state.mods.gameVersion} and install them into Btelcon New&rsquo;s mods folder.</p>
        </div>
        <div className="page-head-actions">
          <button className="btn on-crimson" onClick={() => void call('openFolder', { which: 'mods' })}>
            <Folder size={15} /> Open mods folder
          </button>
        </div>
      </header>

      <div className="stack">
        <JavaModNotice />

        <section className="card toolbar">
          <label className="search">
            <Search size={15} />
            <input type="search" placeholder={`Search mods for Minecraft ${state.mods.gameVersion}`} value={text} onChange={(event) => setText(event.target.value)} spellCheck={false} aria-label="Search mods" />
          </label>
          <select className="select" value={loader} onChange={(event) => setLoader(event.target.value)} aria-label="Mod loader">
            {loaders.map((l) => (
              <option key={l.value} value={l.value}>
                {l.label}
              </option>
            ))}
          </select>
          <select className="select" value={version} onChange={(event) => setVersion(event.target.value)} aria-label="Game version">
            <option value="">All versions</option>
            <option value={state.mods.gameVersion}>Minecraft {state.mods.gameVersion}</option>
          </select>
          <select className="select" value={sort} onChange={(event) => setSort(event.target.value)} aria-label="Sort by">
            {sorts.map((s) => (
              <option key={s.value} value={s.value}>
                {s.label}
              </option>
            ))}
          </select>
        </section>

        <p className="muted page-note">
          Mods come from <strong>Modrinth</strong> and are saved as .jar files in <span className="path">{state.mods.dir}</span>. The game’s JVM supports Fabric and Quilt start-up code within its documented limits; Mixins are read, never applied.
        </p>

        {error && <ErrorCard error={error} onRetry={() => search(text.trim(), loader, 0, version, sort)} />}

        {hits.length > 0 && (
          <ul className="content-list">
            {hits.map((hit) => (
              <ModCard key={hit.projectId} hit={hit} state={state} onInstall={install} failure={failures[hit.projectId]} pending={pending[hit.projectId]} />
            ))}
          </ul>
        )}

        {loading && (
          <div className="list-status" role="status">
            <Spinner size={16} /> {hits.length === 0 ? 'Looking on Modrinth…' : 'Loading…'}
          </div>
        )}
        {!loading && !error && hits.length === 0 && <div className="list-status">No mods found{text ? ` for “${text}”` : ''}.</div>}
        {!loading && more && (
          <div className="btn-row list-more">
            <button className="btn" onClick={() => search(text.trim(), loader, hits.length, version, sort)}>
              Show more
            </button>
          </div>
        )}
      </div>
    </div>
  );
}
