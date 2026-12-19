import { useState } from 'react';
import { Play, Rocket, WifiOff, HardDrive, Shield, ArrowUpRight, Activity } from 'lucide-react';
import { Card, CardContent, CardHeader, CardTitle, CardDescription } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Spinner } from '@/components/ui/spinner';
import { cn } from '@/lib/utils';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';

export function Home() {
  const servers = useAppStore((s) => s.state.servers);
  const lastId = useAppStore((s) => s.state.last_server);
  const local = useAppStore((s) => s.state.local);
  const clientAvailable = useAppStore((s) => s.state.client_available);
  const connection = useAppStore((s) => s.state.connection);
  const refresh = useAppStore((s) => s.refresh);
  const [joining, setJoining] = useState(false);
  const last = servers.find((s) => s.id === lastId) ?? servers[0];

  async function join() {
    if (!last) { notify.warn('No servers to join yet'); return; }
    setJoining(true);
    const id = `join-${Date.now()}`;
    notify.loading(`Launching vodka → ${last.name}`, { id, description: 'Copying TriniHook, spawning vodka.exe…' });
    try {
      const r = await bridge.request<{ ok: boolean; pid: number }>('launcher.connect', { server: last.id });
      await refresh();
      notify.dismiss(id);
      notify.success(`vodka PID ${r.pid}`, { description: `Connected to ${last.address}:${last.port}` });
    } catch (e: unknown) {
      notify.dismiss(id);
      notify.error('Join failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setJoining(false);
    }
  }

  async function disconnect() {
    try {
      await bridge.request('launcher.disconnect');
      await refresh();
      notify.info('Disconnected');
    } catch (e: unknown) {
      notify.error('Disconnect failed', { description: e instanceof Error ? e.message : String(e) });
    }
  }

  const checks = [
    { icon: Rocket,    label: 'VODKA',          ok: !!local.game?.vodka_path,  hint: local.game?.vodka_version ?? 'not detected' },
    { icon: HardDrive, label: 'Game',           ok: !!local.game?.game_path,   hint: local.game?.game_path ? 'selected' : 'not picked' },
    { icon: Shield,    label: 'trinim-client',  ok: clientAvailable,           hint: clientAvailable ? 'present' : 'build the C++ side' },
  ];
  const ready = checks.every((c) => c.ok);
  const active = connection.state !== 'idle';

  return (
    <div>
      {/* Brand hero */}
      <div className="relative mb-6 rounded-xl border border-border bg-gradient-to-br from-card to-background overflow-hidden">
        <div
          className="absolute inset-0 opacity-[0.07] pointer-events-none"
          style={{ background: 'radial-gradient(1200px 300px at 50% -20%, hsl(var(--primary)) 0%, transparent 70%)' }}
        />
        <div className="relative py-6 px-8 flex items-center justify-between gap-6">
          <img src="/logo.png" alt="TriniM" className="h-14 w-auto select-none pointer-events-none" draggable={false} />
          <div className="text-right">
            <div className="caption">Overview</div>
            <div className="text-[14px] text-muted-foreground">Welcome back — one button spawns vodka, injects TriniHook, joins your last server.</div>
          </div>
        </div>
      </div>
      <div className="flex items-center justify-between mb-5">
        <h1 className="text-[22px] font-semibold tracking-tight leading-tight">Ready to join</h1>
        <Badge variant="hot">Alpha</Badge>
      </div>

      <Card className="mb-4">
        <CardContent className="flex items-center gap-6 p-5">
          <div className="flex-1 min-w-0">
            <div className="caption mb-1">Last server</div>
            <div className="flex items-center gap-2 flex-wrap">
              <div className="text-base font-semibold truncate">{last?.name ?? 'No servers yet'}</div>
              {last && <Badge variant="muted">{last.mode ?? 'freeroam'}</Badge>}
              {last && <Badge variant="muted">{last.region ?? 'local'}</Badge>}
              {active && <Badge variant="good">{connection.state.replace(/_/g, ' ')}</Badge>}
            </div>
            <div className="mt-1 text-[12px] font-mono text-muted-foreground">
              {last ? `${last.address}:${last.port}` : 'add a server on the Servers page'}
              {connection.message && <span className="text-foreground/60"> · {connection.message}</span>}
            </div>
          </div>
          <div className="flex items-center gap-2">
            {active ? (
              <Button variant="outline" onClick={disconnect}>Disconnect</Button>
            ) : (
              <Button variant="outline" onClick={() => bridge.request('launcher.play_offline').then(() => notify.info('Offline launch is still stubbed'))}>
                <WifiOff /> Offline
              </Button>
            )}
            <Button onClick={join} disabled={!last || !ready || joining || active}>
              {joining ? <Spinner /> : <Play />} {joining ? 'Launching' : 'Join'}
            </Button>
          </div>
        </CardContent>
      </Card>

      <div className="grid gap-3 md:grid-cols-3 mb-4">
        {checks.map((c) => (
          <Card key={c.label}>
            <CardContent className="p-4">
              <div className="flex items-start justify-between">
                <div className="flex items-center gap-2 text-muted-foreground">
                  <c.icon size={14} />
                  <span className="caption">{c.label}</span>
                </div>
                <span className={cn('h-1.5 w-1.5 rounded-full', c.ok ? 'bg-emerald-400' : 'bg-rose-400')} />
              </div>
              <div className="mt-2 text-[14px] font-medium leading-tight">{c.ok ? 'Ready' : 'Missing'}</div>
              <div className="text-[12px] text-muted-foreground mt-0.5 truncate font-mono">{c.hint}</div>
            </CardContent>
          </Card>
        ))}
      </div>

      <div className="grid gap-3 md:grid-cols-2">
        <Card>
          <CardHeader className="pb-3">
            <CardTitle className="text-[14px] flex items-center gap-2"><Activity size={14} /> Pipeline</CardTitle>
            <CardDescription>What happens when you press Join</CardDescription>
          </CardHeader>
          <CardContent className="pt-0">
            <ol className="space-y-2 text-[13px]">
              {[
                'Launcher copies TriniHook.dll into <vodka>\\mods\\',
                'Spawns vodka.exe run <game> --execute --console series-s',
                'TriniHook opens \\\\.\\pipe\\trinim-hook.<pid>',
                'trinim-client.exe attaches via --larp-pid, TLS-pinned server stream',
              ].map((step, i) => (
                <li key={i} className="flex items-start gap-3">
                  <span className="h-5 w-5 rounded-full border border-border grid place-items-center text-[10px] font-mono text-muted-foreground shrink-0">{i + 1}</span>
                  <span className="text-foreground/80">{step}</span>
                </li>
              ))}
            </ol>
          </CardContent>
        </Card>

        <Card>
          <CardHeader className="pb-3">
            <CardTitle className="text-[14px] flex items-center gap-2">Shortcuts <ArrowUpRight size={12} className="text-muted-foreground" /></CardTitle>
            <CardDescription>Jump into what you'll touch most</CardDescription>
          </CardHeader>
          <CardContent className="pt-0 grid grid-cols-2 gap-2">
            <ShortcutButton onClick={() => bridge.request('launcher.detect_vodka').then(() => refresh()).then(() => notify.success('vodka re-detected'))}>
              Detect vodka
            </ShortcutButton>
            <ShortcutButton onClick={() => bridge.request('launcher.pick_folder', { kind: 'game' }).then(() => refresh())}>
              Pick game folder
            </ShortcutButton>
            <ShortcutButton onClick={() => bridge.request('launcher.refresh').then(() => refresh()).then(() => notify.info('Server list refreshed'))}>
              Refresh servers
            </ShortcutButton>
            <ShortcutButton onClick={() => bridge.request('launcher.open_github')}>Open repo</ShortcutButton>
          </CardContent>
        </Card>
      </div>
    </div>
  );
}

function ShortcutButton({ children, onClick }: React.PropsWithChildren<{ onClick: () => void }>) {
  return (
    <button
      onClick={onClick}
      className="group text-left rounded-md border border-border bg-background/40 hover:bg-accent/60 px-3 py-2.5 text-[13px] text-foreground/80 hover:text-foreground transition-colors flex items-center justify-between"
    >
      <span>{children}</span>
      <ArrowUpRight size={12} className="text-muted-foreground group-hover:text-foreground transition-colors" />
    </button>
  );
}
