import { useEffect } from 'react';
import { AnimatePresence, motion, useReducedMotion } from 'framer-motion';
import { TitleBar } from '@/components/layout/TitleBar';
import { Sidebar } from '@/components/layout/Sidebar';
import { Toasts } from '@/components/layout/Toasts';
import { Home } from '@/pages/Home';
import { Servers } from '@/pages/Servers';
import { Installations } from '@/pages/Installations';
import { Account } from '@/pages/Account';
import { Settings } from '@/pages/Settings';
import { Developer } from '@/pages/Developer';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';
import { useAppStore, type LauncherState } from '@/store/useAppStore';

const PAGES = { home: Home, servers: Servers, installations: Installations, account: Account, settings: Settings, developer: Developer } as const;

export default function App() {
  const page = useAppStore((s) => s.page);
  const setState = useAppStore((s) => s.setState);
  const refresh = useAppStore((s) => s.refresh);
  const prefersReduced = useReducedMotion();
  const reduceMotionSetting = useAppStore((s) => s.state.settings.reduce_motion);
  const reduceMotion = !!prefersReduced || !!reduceMotionSetting;
  const PageView = PAGES[page];

  useEffect(() => {
    refresh().catch((e: unknown) => notify.error('Failed to load state', { description: e instanceof Error ? e.message : String(e) }));

    const unsubs: Promise<() => void>[] = [
      bridge.on<LauncherState>('launcher.update_state', (s) => setState(s)),
      // Backwards-compat: old backends sent `launcher.toast` events. Route them through
      // sonner instead of our own DIY component.
      bridge.on<{ text: string; kind?: 'good' | 'bad' | 'default' }>('launcher.toast', (t) => {
        if (t.kind === 'good') notify.success(t.text);
        else if (t.kind === 'bad') notify.error(t.text);
        else notify.info(t.text);
      }),
      // Progress channel from the backend (connection stages, scan ticks, etc.).
      bridge.on<{ title: string; description?: string; kind?: 'info' | 'success' | 'warn' | 'error' | 'loading'; id?: string }>('launcher.notify', (n) => {
        const kind = n.kind ?? 'info';
        if (kind === 'loading') notify.loading(n.title, { description: n.description, id: n.id });
        else if (kind === 'success') notify.success(n.title, { description: n.description, id: n.id });
        else if (kind === 'warn')    notify.warn(n.title,    { description: n.description, id: n.id });
        else if (kind === 'error')   notify.error(n.title,   { description: n.description, id: n.id });
        else                         notify.info(n.title,    { description: n.description, id: n.id });
      }),
    ];
    return () => { unsubs.forEach((u) => u.then((f) => f())); };
  }, [setState, refresh]);

  const transition = reduceMotion
    ? { duration: 0 }
    : { duration: 0.16, ease: [0.22, 1, 0.36, 1] as const };

  return (
    <div className="flex flex-col h-full bg-background">
      <TitleBar />
      <div className="flex flex-1 min-h-0">
        <Sidebar />
        <main className="flex-1 overflow-auto">
          <div className="max-w-[1100px] mx-auto px-10 py-8">
            <AnimatePresence mode="wait" initial={false}>
              <motion.div
                key={page}
                initial={reduceMotion ? false : { opacity: 0, y: 6 }}
                animate={{ opacity: 1, y: 0 }}
                exit={reduceMotion ? { opacity: 1 } : { opacity: 0, y: -2 }}
                transition={transition}
              >
                <PageView />
              </motion.div>
            </AnimatePresence>
          </div>
        </main>
      </div>
      <Toasts />
    </div>
  );
}
