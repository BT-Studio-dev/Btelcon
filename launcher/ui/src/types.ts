// The launcher's whole state, as the native side (launcher/src/app.cpp) sends it. The UI only draws this and sends messages back.

export type Phase = 'boot' | 'setup' | 'signin' | 'home';

export interface ErrorInfo {
  code: string;
  message: string;
}

export interface StepState {
  id: string;
  label: string;
  status: 'pending' | 'active' | 'done' | 'error' | 'skipped';
  detail: string;
}

export interface Account {
  name: string;
  uuid: string;
  owns: boolean;
  hasProfile: boolean;
  /** The player's head as a data: address (a small PNG); empty when there is no skin to show. */
  avatar: string;
  /** True for the launcher's local profile; it has no Microsoft token or ownership check and can use offline-mode servers. */
  offline?: boolean;
}

export interface InstalledMod {
  title: string;
  version: string;
  file: string;
  loader: string;
}

/** One mod of a search on Modrinth. `icon` is a data: address (empty when there is none): the page may not load pictures from the network itself. */
export interface ModHit {
  projectId: string;
  slug: string;
  title: string;
  description: string;
  author: string;
  icon: string;
  downloads: number;
  categories: string[];
}

export interface ModSearchResult {
  hits: ModHit[];
  offset: number;
  limit: number;
  total: number;
  query: string;
  /** Set when a newer search replaced this one: the page ignores the answer. */
  superseded?: boolean;
}

/** One shader pack of a search on Modrinth. `icon` is a data: address (empty when there is none). */
export interface ShaderListing {
  projectId: string;
  slug: string;
  title: string;
  description: string;
  author: string;
  icon: string;
  downloads: number;
  categories: string[];
}

/** Result of a shader search on Modrinth. */
export interface ShaderSearchResult {
  hits: ShaderListing[];
  offset: number;
  limit: number;
  total: number;
  query: string;
  superseded?: boolean;
}

/** A resource pack this launcher installed from Modrinth. `id` is the name the client knows it by ("file/<file>"). */
export interface InstalledResourcePack {
  id: string;
  projectId: string;
  name: string;
  version: string;
  file: string;
}

/** A world folder in the client's saves folder (what the Saves page lists). */
export interface InstalledWorld {
  folder: string;
  name: string;
}

/** An installed shader pack. */
export interface ShaderPackInfo {
  id: string;
  name: string;
  description: string;
  author: string;
  version: string;
  icon: string;
  iris: boolean;
  native: boolean;
}

export interface LauncherState {
  phase: Phase;
  app: { version: string; mock: boolean; gameVersion: string; clientBundled: boolean; gameDir: string; dataDir: string; logsDir: string; platform: 'windows' | 'linux' | 'macos' | 'android' };
  setup: { steps: StepState[]; error: ErrorInfo | null };
  auth: {
    configured: boolean;
    status: 'signedOut' | 'working' | 'waiting' | 'signedIn';
    message: string;
    error: ErrorInfo | null;
  };
  account: Account | null;
  game: {
    status: 'unknown' | 'missing' | 'ready' | 'working' | 'running';
    phase: string;
    label: string;
    done: number;
    total: number;
    error: ErrorInfo | null;
    version: string;
    data: boolean;
  };
  settings: { keepOpen: boolean; autoUpdate: boolean; darkTheme: boolean; palette: string; defaultSkin: number };
  mods: { dir: string; gameVersion: string; installed: Record<string, InstalledMod>; busy: Record<string, string> };
  shaders: { dir: string; gameVersion: string; installed: Record<string, ShaderPackInfo>; busy: Record<string, string>; enabled: string };
  resourcepacks: { dir: string; gameVersion: string; installed: Record<string, InstalledResourcePack>; busy: Record<string, string>; enabled: string[] };
  worlds: { dir: string; busy: Record<string, string>; installed: InstalledWorld[] };
}

