import { useCallback, useState } from 'react';
import { call } from '../bridge';
import type { LauncherState } from '../types';
import { Box, Check, Download, Globe, Layers, Search, Sparkles, Spinner } from '../icons';
import { ErrorCard } from './ErrorCard';

interface ProjectResult {
  projectId: string;
  slug: string;
  type: string;
  title: string;
  description: string;
  icon: string;
  downloads: number;
  categories: string[];
}

const typeLabels: Record<string, string> = {
  mod: 'Mod',
  shader: 'Shader pack',
  resourcepack: 'Resource pack',
  datapack: 'Data pack',
  modpack: 'Modpack',
  world: 'World (save)',
};

function TypeGlyph({ type }: { type: string }) {
  if (type === 'resourcepack') return <Layers size={15} />;
  if (type === 'shader') return <Sparkles size={15} />;
  if (type === 'world') return <Globe size={15} />;
  if (type === 'modpack') return <Box size={15} />;
  return <Search size={15} />;
}

/** Search by ID: look one Modrinth project up by its id or slug and install it, like Zalith's Search. */
export function SearchByIdPage({ state }: { state: LauncherState }) {
  const [query, setQuery] = useState('');
  const [project, setProject] = useState<ProjectResult | null>(null);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<{ code?: string; message?: string } | null>(null);
  const [failures, setFailures] = useState<Record<string, string>>({});
  const [pending, setPending] = useState<Record<string, boolean>>({});

  const lookup = useCallback(() => {
    const q = query.trim();
    if (!q || loading) return;
    setLoading(true);
    setProject(null);
    setError(null);
    const gaveUp = window.setTimeout(() => {
      setLoading(false);
      setError({ code: 'network', message: 'The lookup took too long. Check your connection and try again.' });
    }, 45000);
    call<ProjectResult>('getProject', { id: q })
      .then((result) => {
        window.clearTimeout(gaveUp);
        setProject(result);
        setLoading(false);
      })
      .catch((reason: Error & { code?: string }) => {
        window.clearTimeout(gaveUp);
        setError({ code: reason.code, message: reason.message });
        setLoading(false);
      });
  }, [query, loading]);

  const install = (target: ProjectResult) => {
    if (pending[target.projectId] || state.mods.busy[target.projectId]) return;
    setFailures((previous) => {
      const rest = { ...previous };
      delete rest[target.projectId];
      return rest;
    });
    setPending((previous) => ({ ...previous, [target.projectId]: true }));
    const clear = () =>
      setPending((previous) => {
        const rest = { ...previous };
        delete rest[target.projectId];
        return rest;
      });
    const method =
      target.type === 'shader' ? 'installShader' : target.type === 'resourcepack' ? 'installResourcePack' : target.type === 'world' ? 'installWorld' : 'installMod';
    call(method, { projectId: target.projectId, title: target.title, loader: '' })
      .then(clear)
      .catch((reason: Error) => {
        clear();
        setFailures((previous) => ({ ...previous, [target.projectId]: reason.message }));
      });
  };

  const installedEntry =
    project?.type === 'resourcepack'
      ? state.resourcepacks.installed[project.projectId]
      : project?.type === 'mod'
        ? state.mods.installed[project.projectId]
        : undefined;
  const installedAs = installedEntry ? { file: installedEntry.file } : undefined;
  const failure = project ? failures[project.projectId] : undefined;
  const busy = project ? pending[project.projectId] ?? false : false;

  return (
    <div className="page">
      <header className="page-head">
        <div>
          <h1>Search by ID</h1>
          <p>Paste a Modrinth project id or slug — the short code at the end of its modrinth.com page — to open that project directly.</p>
        </div>
      </header>

      <div className="stack">
        <section className="card toolbar">
          <label className="search">
            <Search size={15} />
            <input
              type="search"
              placeholder="Project id or slug, e.g. sodium or AAN77aZg"
              value={query}
              onChange={(event) => setQuery(event.target.value)}
              onKeyDown={(event) => {
                if (event.key === 'Enter') lookup();
              }}
              spellCheck={false}
              aria-label="Modrinth project id or slug"
            />
          </label>
          <button className="btn brand" onClick={lookup} disabled={loading || query.trim() === ''}>
            {loading ? <Spinner size={14} /> : <Search size={14} />} Look up
          </button>
        </section>

        <p className="muted page-note">
          The id is accepted in both forms Modrinth gives you, and it works for mods, resource packs, shaders and worlds alike.
        </p>

        {error && <ErrorCard error={error} onRetry={lookup} />}
        {loading && (
          <div className="list-status" role="status">
            <Spinner size={16} /> Looking up “{query.trim()}” on Modrinth…
          </div>
        )}

        {project && !loading && (
          <section className="card">
            <div className="mod-head">
              {project.icon ? (
                <img className="mod-icon" src={project.icon} alt="" loading="lazy" />
              ) : (
                <span className="mod-icon missing" aria-hidden="true">
                  <TypeGlyph type={project.type} />
                </span>
              )}
              <div className="mod-title">
                <div className="mod-name">
                  {project.title}
                </div>
                <div className="mod-categories">
                  <span className="chip">{typeLabels[project.type] ?? project.type}</span>
                  <span className="mod-version">{project.downloads.toLocaleString()} downloads</span>
                  {project.categories.map((category) => (
                    <span key={category} className="chip">
                      {category}
                    </span>
                  ))}
                </div>
                {project.description && <p className="mod-description">{project.description}</p>}
                {failure && <div className="mod-error">{failure}</div>}
              </div>
              <div className="mod-action">
                {project.type === 'modpack' || project.type === 'datapack' ? (
                  <span className="mod-version">{typeLabels[project.type]}s cannot be installed here yet</span>
                ) : busy ? (
                  <button className="btn small" disabled title="Installing…">
                    <Spinner size={14} /> Installing
                  </button>
                ) : installedAs ? (
                  <button className="btn small installed" disabled title={installedAs.file}>
                    <Check size={14} /> Installed
                  </button>
                ) : (
                  <button className="btn small brand" onClick={() => install(project)}>
                    <Download size={14} /> Install
                  </button>
                )}
              </div>
            </div>
          </section>
        )}
      </div>
    </div>
  );
}
