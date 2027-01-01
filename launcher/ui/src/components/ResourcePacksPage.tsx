import { useCallback, useEffect, useRef, useState } from 'react';
import { call } from '../bridge';
import { Check, Cross, Download, Folder, Layers, Search, Spinner } from '../icons';
import type { InstalledResourcePack, LauncherState, ModHit, ModSearchResult } from '../types';
import { ErrorCard } from './ErrorCard';

interface ResourcePackCardProps {
  pack: InstalledResourcePack;
  active: boolean;
  onToggle: (pack: InstalledResourcePack, enabled: boolean) => void;
  onRemove: (pack: InstalledResourcePack) => void;
}

function ResourcePackCard({ pack, active, onToggle, onRemove }: ResourcePackCardProps) {
  return (
    <li className="shader-pack">
      <span className="shader-icon placeholder" aria-hidden="true">
        <Layers size={26} />
      </span>
      <div className="shader-text">
        <div className="shader-head">
          <span className="shader-title">{pack.name}</span>
        </div>
        <p className="shader-desc">{pack.file}</p>
        <div className="shader-meta">
          {pack.version && <span>v{pack.version}</span>}
          <span className={`chip ${active ? 'iris' : ''}`}>{active ? 'On' : 'Off'}</span>
        </div>
      </div>
      <div className="shader-action">
        {active ? (
          <button className="btn small installed" onClick={() => onToggle(pack, false)} title="Currently on: click to turn off">
            <Check size={14} /> On
          </button>
        ) : (
          <button className="btn small brand" onClick={() => onToggle(pack, true)}>
            <Check size={14} /> Turn on
          </button>
        )}
        <button className="btn small danger" onClick={() => onRemove(pack)} aria-label="Remove">
          <Cross size={14} /> Remove
        </button>
      </div>
    </li>
  );
}

interface PackListingCardProps {
  listing: ModHit;
  onInstall: (listing: ModHit) => void;
  busy: string | boolean;
}

function PackListingCard({ listing, onInstall, busy }: PackListingCardProps) {
  return (
    <li className="shader-pack">
      {listing.icon ? (
        <img className="shader-icon" src={listing.icon} alt="" width={64} height={64} draggable={false} />
      ) : (
        <span className="shader-icon placeholder" aria-hidden="true">
          <Layers size={26} />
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

export function ResourcePacksPage({ state }: { state: LauncherState }) {
  const [text, setText] = useState('');
  const [tab, setTab] = useState<'installed' | 'modrinth'>('installed');
  const [listings, setListings] = useState<ModHit[]>([]);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<{ code?: string; message?: string } | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [pending, setPending] = useState<Record<string, boolean>>({});
  const [version, setVersion] = useState(state.app.gameVersion);
  const [sort, setSort] = useState('');
  const latest = useRef(0);
  // A state from an older native side (or a half-written one) may lack `resourcepacks`: never let that blank the launcher.
  const packs: LauncherState['resourcepacks'] = state.resourcepacks ?? { dir: '', gameVersion: '', installed: {}, busy: {}, enabled: [] };
  const installed = packs.installed ?? {};
  const busy = packs.busy ?? {};
  const enabled = packs.enabled ?? [];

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
    call<ModSearchResult>('searchResourcePacks', { query, offset, gameVersion: gameVersionValue, sort: sortValue })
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
    call('installResourcePack', { projectId: listing.projectId, title: listing.title })
      .then(() => clearPending(listing.projectId))
      .catch((reason: Error) => fail(reason, listing.projectId));
  };

  const toggle = (pack: InstalledResourcePack, on: boolean) => {
    setNotice(null);
    call('enableResourcePack', { id: pack.file, enabled: on }).catch(fail);
  };

  const remove = (pack: InstalledResourcePack) => {
    setNotice(null);
    call('removeResourcePack', { id: pack.file }).catch(fail);
  };

  const openFolder = () => {
    call('openFolder', { which: 'resourcepacks' });
  };

  const installedPacks = Object.values(installed);
  const more = listings.length < total;

  return (
    <div className="page">
      <header className="page-head">
        <div>
          <h1>Resource Packs</h1>
          <p>Texture, model and sound packs for Btelcon New, from Modrinth. Several can be on at once; the ones higher in the game's list go over the lower ones.</p>
        </div>
        <div className="page-head-actions">
          <button className="btn on-crimson" onClick={openFolder}>
            <Folder size={15} /> Open resource packs folder
          </button>
        </div>
      </header>

      <div className="stack">
        <section className="card toolbar">
          <div className="segmented" role="tablist" aria-label="Resource packs">
            <button className={`seg-btn ${tab === 'installed' ? 'active' : ''}`} role="tab" aria-selected={tab === 'installed'} onClick={() => setTab('installed')}>
              <Layers size={15} /> Installed ({installedPacks.length})
            </button>
            <button className={`seg-btn ${tab === 'modrinth' ? 'active' : ''}`} role="tab" aria-selected={tab === 'modrinth'} onClick={() => setTab('modrinth')}>
              <Search size={15} /> Modrinth ({total})
            </button>
          </div>
          {tab === 'modrinth' && (
            <label className="search">
              <Search size={15} />
              <input
                type="search"
                placeholder="Search resource packs on Modrinth…"
                value={text}
                onChange={(event) => setText(event.target.value)}
                spellCheck={false}
                aria-label="Search resource packs"
              />
            </label>
          )}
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
          Packs come from <strong>Modrinth</strong> and are saved as .zip files in <span className="path">{packs.dir}</span>. Switch one on here, or in the game's own Resource Packs screen — they share the list.
        </p>

        {notice && (
          <div className="shaders-status" role="alert">
            {notice}
          </div>
        )}
        {error && <ErrorCard error={error} onRetry={() => search(text.trim(), 0, version, sort)} />}

        {tab === 'installed' && installedPacks.length > 0 && (
          <ul className="content-list">
            {installedPacks.map((pack) => (
              <ResourcePackCard key={pack.id} pack={pack} active={enabled.includes(pack.id)} onToggle={toggle} onRemove={remove} />
            ))}
          </ul>
        )}
        {tab === 'modrinth' && listings.length > 0 && (
          <ul className="content-list">
            {listings.map((listing) => (
              <PackListingCard key={listing.projectId} listing={listing} onInstall={install} busy={pending[listing.projectId] || busy[listing.projectId] || false} />
            ))}
          </ul>
        )}

        {loading && (
          <div className="list-status" role="status">
            <Spinner size={16} /> {listings.length === 0 ? 'Looking on Modrinth…' : 'Loading…'}
          </div>
        )}
        {!loading && !error && (tab === 'installed' ? installedPacks.length === 0 : listings.length === 0) && (
          <div className="list-status">
            {tab === 'installed'
              ? 'No resource packs installed. Download one from Modrinth or drop a .zip here.'
              : `No resource packs found${text ? ` for “${text}”` : ''}.`}
          </div>
        )}
        {!loading && tab === 'modrinth' && more && (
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
