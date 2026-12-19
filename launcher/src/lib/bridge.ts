// Tauri invoke bridge, matching the SixM `launcher.*` JSON-RPC method surface so our
// backend stays wire-compatible with the shape we already documented.
//
// Everything the UI needs from the native side goes through `bridge.request(method, args?)`.
// Events pushed from the backend arrive via `bridge.on(event, cb)`.

import { invoke } from '@tauri-apps/api/core';
import { listen, type UnlistenFn } from '@tauri-apps/api/event';

export type LauncherMethod =
  | 'launcher.state'
  | 'launcher.settings'
  | 'launcher.update_state'
  | 'launcher.servers'
  | 'launcher.server'
  | 'launcher.refresh'
  | 'launcher.add_server'
  | 'launcher.remove_server'
  | 'launcher.favourite'
  | 'launcher.probe_server'
  | 'launcher.directory_fetch'
  | 'launcher.connect'
  | 'launcher.disconnect'
  | 'launcher.connection'
  | 'launcher.play_offline'
  | 'launcher.trust_pin'
  | 'launcher.detect_vodka'
  | 'launcher.detect_game'
  | 'launcher.install'
  | 'launcher.installation'
  | 'launcher.installation_folder'
  | 'launcher.pick_folder'
  | 'launcher.open_folder'
  | 'launcher.manage_world'
  | 'launcher.account'
  | 'launcher.graphics'
  | 'launcher.graphics_import'
  | 'launcher.look'
  | 'launcher.selftest_result'
  | 'launcher.performance'
  | 'launcher.hardware'
  | 'launcher.mods'
  | 'launcher.mods_scan'
  | 'launcher.diagnostics'
  | 'launcher.diagnostics_export'
  | 'launcher.fault'
  | 'launcher.trace'
  | 'launcher.log'
  | 'launcher.capture_ready'
  | 'launcher.open_github'
  | 'launcher.update'
  | 'launcher.restart_to_update'
  | 'launcher.cmd';

export async function request<T = unknown>(method: LauncherMethod, args?: Record<string, unknown>): Promise<T> {
  return invoke<T>('launcher_request', { method, args: args ?? {} });
}

export function on<T = unknown>(event: string, cb: (payload: T) => void): Promise<UnlistenFn> {
  return listen<T>(event, (ev) => cb(ev.payload));
}

export const bridge = { request, on };
