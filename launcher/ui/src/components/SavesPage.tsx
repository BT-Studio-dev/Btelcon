import { useCallback, useEffect, useRef, useState } from 'react';
import { call } from '../bridge';
import { Download, Folder, Globe, Search, Spinner } from '../icons';
import type { LauncherState, ModHit, ModSearchResult } from '../types';
import { ErrorCard } from './ErrorCard';

interface WorldListingCardProps {
  listing: ModHit;
  onInstall: (listing: ModHit) => void;
  busy: string | boolean;
}

function WorldListingCard({ listing, onInstall, busy }: WorldListingCardProps) {
  return (
    <li className="shader-pack">
      {listing.icon ? (
        <img className="shader-icon" src={listing.icon} alt="" width={64} height={64} draggable={false} />
      ) : (
        <span className="shader-icon placeholder" aria-hidden="true">
          <Globe size={26} />
        </span>
      )}
      <div className="shader-text">
        <div className="shader-head">
          <span className="shader-title">{listing.title}</span>
        </div>
        <p className="shader-desc">{listing.description || 'No description'}</p>
        <div className="shader-meta">
          <span>
            <Download size={13} /> {listing.downloads.toLocaleString()} downloads
          </span>
          {listing.author && <span>by {listing.author}</span>}
        </div>
      </div>
      <div className="shader-action">
        {busy ? (
          <button className="btn small" disabled>
            <Spinner size={14} /> Installing
          </button>
        ) : (
          <button className="btn small brand" onClick={() => onInstall(listing)}>
            <Download size={14} /> Install
          </button>
        )}
      </div>
    </li>
  );
}

const sorts = [
  { value: '', label: 'Sort: best match' },
  { value: 'downloads', label: 'Sort: most downloads' },
  { value: 'follows', label: 'Sort: most followers' },
  { value: 'newest', label: 'Sort: newest' },
  { value: 'updated', label: 'Sort: recently updated' },
];

export function SavesPage({ state }: { state: LauncherState }) {
  const [text, setText] = useState('');
  const [listings, setListings] = useState<ModHit[]>([]);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<{ code?: string; message?: string } | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [pending, setPending] = useState<Record<string, boolean>>({});
  const [version, setVersion] = useState(state.app.gameVersion);
  const [sort, setSort] = useState('');
  const latest = useRef(0);
  // A state from an older native side (or a half-written one) may lack `worlds`: never let that blank the launcher.
  const worlds: LauncherState['worlds'] = state.worlds ?? { dir: '', busy: {}, installed: [] };
  const installed = worlds.installed ?? [];
  const busy = worlds.busy ?? {};

  // Modrinth answers one page at a time, so "Show more" asks for the page starting at what is already shown.
  const search = useCallback((query: string, offset: number, gameVersionValue: string, sortValue: string) => {
    const mine = ++latest.current;
    setLoading(true);
    setError(null);
    // A request that never answers must not hold the spinner for ever: the native side bounds it too, but this says so sooner and lets the player retry.
    const gaveUp = window.setTimeout(() => {
      if (mine !== latest.current) return;
      setLoading(false);
      setError({ code: 'network', message: 'The search took too long. Check your connection and try again.' });
    }, 45000);
    call<ModSearchResult>('searchWorlds', { query, offset, gameVersion: gameVersionValue, sort: sortValue })
      .then((result) => {
        window.clearTimeout(gaveUp);
        if (mine !== latest.current || result.superseded) return;
        setListings((previous) => (offset === 0 ? result.hits : [...previous, ...result.hits]));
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

  useEffect(() => {
    const timer = window.setTimeout(() => search(text.trim(), 0, version, sort), text === '' ? 0 : 350);
    return () => window.clearTimeout(timer);
  }, [text, version, sort, search]);

  const clearPending = (projectId: string) =>
    setPending((previous) => {
      const rest = { ...previous };
      delete rest[projectId];
      return rest;
    });
  const fail = (reason: Error, projectId?: string) => {
    if (projectId) clearPending(projectId);
    setNotice(reason.message || 'Something went wrong.');
  };

  const install = (listing: ModHit) => {
    // Mark it before asking the native side, so a second click cannot produce "already being installed".
    if (pending[listing.projectId] || busy[listing.projectId]) return;
    setNotice(null);
    setPending((previous) => ({ ...previous, [listing.projectId]: true }));
    call<{ folder?: string }>('installWorld', { projectId: listing.projectId, title: listing.title })
      .then((result) => {
        clearPending(listing.projectId);
        setNotice(`Installed “${result?.folder || listing.title}” into your saves folder. It is in the game's world list now.`);
      })
      .catch((reason: Error) => fail(reason, listing.projectId));
  };

  const openFolder = () => {
    call('openFolder', { which: 'saves' });
  };

  const more = listings.length < total;

  return (
    <div className="page">
      <header className="page-head">
        <div>
          <h1>Saves</h1>
          <p>Download worlds from Modrinth straight into the game's saves folder.</p>
        </div>
        <div className="page-head-actions">
          <button className="btn on-crimson" onClick={openFolder}>
            <Folder size={15} /> Open saves folder
          </button>
        </div>
      </header>

      <div className="stack">
        <section className="card toolbar">
          <label className="search">
            <Search size={15} />
            <input
              type="search"
              placeholder="Search worlds on Modrinth…"
              value={text}
              onChange={(event) => setText(event.target.value)}
              spellCheck={false}
              aria-label="Search worlds"
            />
          </label>
          <select className="select" value={version} onChange={(event) => setVersion(event.target.value)} aria-label="Game version">
            <option value="">All versions</option>
            <option value={state.app.gameVersion}>Minecraft {state.app.gameVersion}</option>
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
          Worlds come from <strong>Modrinth</strong> and are unpacked into <span className="path">{worlds.dir}</span>. A world you already have there is never overwritten.
        </p>

        {notice && (
          <div className="shaders-status" role="alert">
            {notice}
          </div>
        )}
        {error && <ErrorCard error={error} onRetry={() => search(text.trim(), 0, version, sort)} />}

        {installed.length > 0 && (
          <>
            <h2 className="section-title">In your saves folder ({installed.length})</h2>
            <ul className="content-list">
              {installed.map((world) => (
                <li key={world.folder} className="shader-pack">
                  <span className="shader-icon placeholder" aria-hidden="true">
                    <Globe size={26} />
                  </span>
                  <div className="shader-text">
                    <div className="shader-head">
                      <span className="shader-title">{world.name}</span>
                    </div>
                    <p className="shader-desc">{world.folder}</p>
                  </div>
                </li>
              ))}
            </ul>
          </>
        )}

        {listings.length > 0 && (
          <ul className="content-list">
            {listings.map((listing) => (
              <WorldListingCard key={listing.projectId} listing={listing} onInstall={install} busy={pending[listing.projectId] || busy[listing.projectId] || false} />
            ))}
          </ul>
        )}

        {loading && (
          <div className="list-status" role="status">
            <Spinner size={16} /> {listings.length === 0 ? 'Looking on Modrinth…' : 'Loading…'}
          </div>
        )}
        {!loading && !error && listings.length === 0 && <div className="list-status">{`No worlds found${text ? ` for “${text}”` : ''}.`}</div>}
        {!loading && more && (
          <div className="btn-row list-more">
            <button className="btn" onClick={() => search(text.trim(), listings.length, version, sort)}>
              Show more
            </button>
          </div>
        )}
      </div>
    </div>
  );
}
