import type { ReactNode } from 'react';
import { call } from '../bridge';
import { Folder, SignOut } from '../icons';
import type { LauncherState } from '../types';
import { Avatar } from './Avatar';

const skinNames = ['Automatic', 'Alex (slim)', 'Ari (slim)', 'Efe (slim)', 'Kai (slim)', 'Makena (slim)', 'Noor (slim)', 'Steve (slim)', 'Sunny (slim)', 'Zuri (slim)',
  'Alex (wide)', 'Ari (wide)', 'Efe (wide)', 'Kai (wide)', 'Makena (wide)', 'Noor (wide)', 'Steve (wide)', 'Sunny (wide)', 'Zuri (wide)'];

const palettes = [
  { value: 'crimson', label: 'Crimson', color: '#d92b39' },
  { value: 'embermire', label: 'Embermire', color: '#d96a26' },
  { value: 'velvet-rose', label: 'Velvet Rose', color: '#c2447d' },
  { value: 'mistwave', label: 'Mistwave', color: '#2f6fd0' },
  { value: 'glacier', label: 'Glacier', color: '#1593ad' },
  { value: 'verdant', label: 'Verdant', color: '#3d8b4f' },
  { value: 'urban-ash', label: 'Urban Ash', color: '#64798c' },
  { value: 'forest-dawn', label: 'Forest Dawn', color: '#4a7d5c' },
];

function Row({ title, description, children }: { title: string; description?: string; children: ReactNode }) {
  return (
    <div className="setting">
      <div className="setting-text">
        <div className="setting-title">{title}</div>
        {description && <div className="setting-desc">{description}</div>}
      </div>
      <div className="setting-control">{children}</div>
    </div>
  );
}

function Switch({ checked, onChange, label }: { checked: boolean; onChange: (value: boolean) => void; label: string }) {
  return (
    <label className="switch-wrap">
      <input type="checkbox" role="switch" aria-label={label} checked={checked} onChange={(e) => onChange(e.target.checked)} />
      <span className="switch" aria-hidden="true" />
    </label>
  );
}

export function SettingsPage({ state }: { state: LauncherState }) {
  const account = state.account;
  return (
    <div className="page narrow">
      <header className="page-head">
        <div>
          <h1>Settings</h1>
          <p>How the launcher updates, where its files live, and the account it uses.</p>
        </div>
      </header>

      <section className="card">
        <h2>General</h2>
        {state.app.platform !== 'macos' && state.app.platform !== 'android' && (
          <Row title="Update Btelcon New automatically" description={state.app.platform === 'linux'
            ? 'Check GitHub at startup. The portable FalconLauncher-linux-x86_64 uses the verified update on its next launch.'
            : 'Check GitHub at startup and install verified updates for the launcher and bundled client.'}>
            <Switch label="Update Btelcon New automatically" checked={state.settings.autoUpdate} onChange={(value) => void call('setSetting', { key: 'autoUpdate', value })} />
          </Row>
        )}
        {state.app.platform !== 'android' && (
          <Row title="Keep the launcher open while Btelcon New runs" description="Otherwise the launcher minimises when the game starts and comes back when you close it.">
            <Switch label="Keep the launcher open while Btelcon New runs" checked={state.settings.keepOpen} onChange={(value) => void call('setSetting', { key: 'keepOpen', value })} />
          </Row>
        )}
        <Row title="Dark theme" description="Use dark surfaces in the launcher and on Android.">
          <Switch label="Dark theme" checked={state.settings.darkTheme ?? false} onChange={(value) => void call('setSetting', { key: 'darkTheme', value })} />
        </Row>
        <Row title="Color theme" description="Launcher colors, in light and dark. Crimson is the Btelcon red.">
          <div className="palette-row" role="radiogroup" aria-label="Color theme">
            {palettes.map((p) => (
              <button
                key={p.value}
                type="button"
                role="radio"
                aria-checked={(state.settings.palette ?? 'crimson') === p.value}
                className={`palette-chip ${(state.settings.palette ?? 'crimson') === p.value ? 'active' : ''}`}
                onClick={() => void call('setSetting', { key: 'palette', value: p.value })}
              >
                <span className="palette-dot" style={{ background: p.color }} aria-hidden="true" />
                {p.label}
              </button>
            ))}
          </div>
        </Row>
      </section>

      <section className="card">
        <h2>Files</h2>
        <Row title="Btelcon folder" description={state.app.dataDir}>
          <button className="btn small" onClick={() => void call('openFolder', { which: 'data' })}>
            <Folder size={14} /> Open
          </button>
        </Row>
        <Row title="Game files" description={state.app.gameDir}>
          <button className="btn small" onClick={() => void call('openFolder', { which: 'game' })}>
            <Folder size={14} /> Open
          </button>
        </Row>
        <Row title="Client logs" description={`${state.app.logsDir} — What the game did: latest.log while it runs, then a file named by the time it started.`}>
          <button className="btn small" onClick={() => void call('openFolder', { which: 'logs' })}>
            <Folder size={14} /> Open
          </button>
        </Row>
      </section>

      {account && account.hasProfile && (
        <section className="card">
          <h2>Account</h2>
          <div className="setting">
            <div className="setting-who">
              <Avatar name={account.name} avatar={account.avatar} size={40} />
              <div>
                <div className="setting-title">{account.name}</div>
                <div className="setting-desc">{account.offline ? 'Local offline profile · offline-mode servers' : 'Signed in with Microsoft'}</div>
              </div>
            </div>
            <div className="setting-control">
              <button className="btn small danger" onClick={() => void call('signOut')}>
                <SignOut size={14} /> {account.offline ? 'Remove offline profile' : 'Sign out'}
              </button>
            </div>
          </div>
        </section>
      )}

      <section className="card">
        <h2>Skin</h2>
        <Row title="Default skin" description="Choose a Minecraft default skin for the local player. Automatic uses the account skin when one is available.">
          <select className="select" aria-label="Default skin" value={state.settings.defaultSkin ?? -1} onChange={(event) => void call('setSetting', { key: 'defaultSkin', value: Number(event.target.value) })}>
            {skinNames.map((name, index) => <option key={name} value={index - 1}>{name}</option>)}
          </select>
        </Row>
      </section>

      <section className="card">
        <h2>About</h2>
        <Row title="Btelcon New Launcher" description={`Version ${state.app.version}${state.app.mock ? ' · demo mode' : ''}`}>
          <span className="muted">Minecraft {state.app.gameVersion}</span>
        </Row>
      </section>
    </div>
  );
}
