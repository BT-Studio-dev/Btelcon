import { useState } from 'react';
import { call } from '../bridge';
import { Lock, Microsoft, Spinner } from '../icons';
import { falconLogo } from '../logo';
import type { LauncherState } from '../types';
import { ErrorCard } from './ErrorCard';

export function SignIn({ state }: { state: LauncherState }) {
  const { auth } = state;
  const waiting = auth.status === 'waiting';
  const busy = auth.status === 'working';
  const [offlineName, setOfflineName] = useState('');
  const [offlineBusy, setOfflineBusy] = useState(false);
  const [offlineError, setOfflineError] = useState('');

  const submitOffline = async () => {
    const name = offlineName.trim();
    if (!/^[A-Za-z0-9_]{1,16}$/.test(name)) {
      setOfflineError('Use 1-16 letters, numbers, or underscores for the offline player name.');
      return;
    }
    setOfflineBusy(true);
    setOfflineError('');
    try {
      await call('startOffline', { name });
    } catch (error) {
      setOfflineError(error instanceof Error ? error.message : 'The offline profile could not be created.');
    } finally {
      setOfflineBusy(false);
    }
  };

  return (
    <main className="page centered">
      <div className="auth-stack">
        <section className="auth-card">
          <header className="auth-banner">
            <img className="auth-logo" src={falconLogo} alt="" width={64} height={64} draggable={false} />
            <h1>{waiting ? 'Finish in the Microsoft window' : 'Sign in to Btelcon New'}</h1>
          </header>
          <div className="auth-body">
            {waiting ? (
              <>
                <p>Sign in with the account you play Minecraft with. This page continues by itself.</p>
                <div className="auth-wait">
                  <Spinner size={18} /> Waiting for Microsoft…
                </div>
                <button className="btn" onClick={() => void call('cancelSignIn')}>
                  Cancel
                </button>
              </>
            ) : (
              <>
                <p>Use a Microsoft account that owns Minecraft: Java Edition, or choose the local offline profile below. Btelcon New never sees your Microsoft password.</p>
                <button className="btn microsoft" disabled={busy || !auth.configured} onClick={() => void call('signIn')}>
                  {busy ? <Spinner size={18} /> : <Microsoft size={18} />}
                  {busy ? auth.message || 'Signing you in…' : 'Sign in with Microsoft'}
                </button>
                {!busy && auth.message && <div className="auth-note">{auth.message}</div>}
                <div className="auth-fine">
                  <Lock size={13} /> {state.app.platform === 'windows' ? 'Your Microsoft sign-in is stored encrypted for your Windows user only.' : 'Your Microsoft sign-in is kept in a file that only your user can read.'}
                </div>
              </>
            )}
          </div>
        </section>

        <section className="auth-card offline-card">
          <div className="auth-body">
            <h2>Play offline</h2>
            <p>Create a local player name for offline play and offline-mode servers. No Microsoft sign-in is needed.</p>
            <form className="offline-form" onSubmit={(event) => { event.preventDefault(); void submitOffline(); }}>
              <label htmlFor="offline-player-name">Local player name</label>
              <input
                id="offline-player-name"
                value={offlineName}
                maxLength={16}
                autoComplete="off"
                spellCheck={false}
                placeholder="PlayerName"
                disabled={offlineBusy || busy}
                onChange={(event) => { setOfflineName(event.target.value); setOfflineError(''); }}
              />
              <button className="btn brand" type="submit" disabled={offlineBusy || busy}>
                {offlineBusy ? <Spinner size={16} /> : null}
                {offlineBusy ? 'Creating profile…' : 'Continue offline'}
              </button>
            </form>
            <p className="offline-note">Offline-mode servers are available. Friends, Realms, and Microsoft account features require a signed-in account.</p>
            {offlineError && <div className="offline-error" role="alert">{offlineError}</div>}
          </div>
        </section>
        {auth.error && <ErrorCard error={auth.error} onRetry={auth.configured ? () => void call('signIn') : undefined} retryLabel="Try again" />}
      </div>
    </main>
  );
}
