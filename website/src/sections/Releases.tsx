import { useState } from 'react';
import { REPO, changelog } from '../data';
import { Arrow } from '../icons';
import { Section } from '../ui';

export function Releases() {
  const [active, setActive] = useState(0);
  const release = changelog[active];

  return (
    <Section
      id="releases"
      index="05"
      title="Built in the open."
      lead="Each release is a list of real changes. The three most recent are here; the full history is on GitHub."
    >
      <div className="release-picker" role="group" aria-label="Choose a release">
        {changelog.map((r, i) => (
          <button key={r.version} type="button" aria-pressed={i === active} className={i === active ? 'on' : undefined} onClick={() => setActive(i)}>
            <span className="mono">v{r.version}</span>
            <span className="release-date">{r.date}</span>
          </button>
        ))}
      </div>

      <article className="release" aria-label={`Btelcon ${release.version}`}>
        <header className="release-head">
          <h3>
            Btelcon {release.version}
            {active === 0 ? <span className="flag mono">{release.version.includes('beta') ? 'Beta' : 'Latest'}</span> : null}
          </h3>
          <a className="text-link" href={`${REPO}/releases/tag/v${release.version}`} target="_blank" rel="noreferrer">
            Release notes
            <Arrow />
          </a>
        </header>
        <p className="release-summary">{release.summary}</p>
        <ul className="release-items">
          {release.items.map((item) => (
            <li key={item}>{item}</li>
          ))}
        </ul>
      </article>

      <p className="note">
        <a className="text-link" href={`${REPO}/releases`} target="_blank" rel="noreferrer">
          All releases on GitHub
          <Arrow />
        </a>
      </p>
    </Section>
  );
}
