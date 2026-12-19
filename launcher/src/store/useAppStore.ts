// Global UI state. Mirrors the backend's LauncherState and exposes a `refresh()` that
// re-fetches it. Every mutation in a page should either await refresh() or trust the
// `launcher.update_state` event — both routes lead here, so the UI reliably redraws.
import { create } from 'zustand';
import { bridge } from '@/lib/bridge';

export type ConnectionState =
  | 'idle'
  | 'connecting'
  | 'authenticating'
  | 'loading_character'
  | 'synchronising_world'
  | 'spawning'
  | 'connected'
  | 'reconnecting'
  | 'disconnected'
  | 'failed';

export interface Server {
  id: string;
  name: string;
  address: string;
  port: number;
  mode?: string;
  region?: string;
  players?: number;
  capacity?: number;
  ping_ms?: number | null;
  favourite?: boolean;
  tls_pin?: string;
}

export interface Settings {
  developer_mode?: boolean;
  reduce_motion?: boolean;
  launcher_language?: string;
}

export interface GameDetection {
  vodka_path?: string;
  vodka_version?: string;
  game_path?: string;
  game_version?: string;
  detected: boolean;
}

export interface Account {
  state: 'unavailable' | 'signed_out' | 'signed_in' | 'verifying';
  display_name?: string;
  email?: string;
}

export interface LauncherState {
  servers: Server[];
  settings: Settings;
  connection: { state: ConnectionState; message?: string };
  local: { game?: GameDetection };
  last_server?: string;
  client_available: boolean;
  account: Account;
}

export type Page = 'home' | 'servers' | 'installations' | 'account' | 'settings' | 'developer';

interface AppStore {
  page: Page;
  state: LauncherState;
  // generation increments with every state replacement so selectors that would be equal-by-
  // reference (e.g. `game` when nothing changed) can observe a bump when needed.
  generation: number;
  setPage: (p: Page) => void;
  setState: (s: LauncherState) => void;
  refresh: () => Promise<void>;
}

const initialState: LauncherState = {
  servers: [],
  settings: {},
  connection: { state: 'idle' },
  local: {},
  client_available: false,
  account: { state: 'unavailable' },
};

export const useAppStore = create<AppStore>((set) => ({
  page: 'home',
  state: initialState,
  generation: 0,
  setPage: (page) => set({ page }),
  setState: (state) => set((s) => ({ state, generation: s.generation + 1 })),
  refresh: async () => {
    const next = await bridge.request<LauncherState>('launcher.state');
    set((s) => ({ state: next, generation: s.generation + 1 }));
  },
}));
