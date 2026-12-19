import { useMemo, useState } from 'react';
import { Play, Star, RefreshCw, Search, Plus } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Spinner } from '@/components/ui/spinner';
import { SectionHead } from '@/components/ui/section-head';
import { cn } from '@/lib/utils';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';

export function Servers() {
  const servers = useAppStore((s) => s.state.servers);
  const refresh = useAppStore((s) => s.refresh);
  const [q, setQ] = useState('');
  const [favFilter, setFavFilter] = useState(false);
  const [joiningId, setJoiningId] = useState<string | null>(null);
  const [refreshing, setRefreshing] = useState(false);

  const filtered = useMemo(() => {
    const needle = q.trim().toLowerCase();
    return servers.filter((s) => {
      if (favFilter && !s.favourite) return false;
      if (!needle) return true;
      return [s.name, s.address, s.mode, s.region].filter(Boolean).some((v) => String(v).toLowerCase().includes(needle));
    });
  }, [servers, q, favFilter]);

  async function doRefresh() {
    setRefreshing(true);
    const id = `refresh-${Date.now()}`;
    notify.loading('Refreshing directory', { id });
    try {
      await bridge.request('launcher.refresh');
      await refresh();
      notify.dismiss(id);
      notify.success('Directory refreshed', { description: `${servers.length} server${servers.length === 1 ? '' : 's'} known` });
    } catch (e: unknown) {
      notify.dismiss(id);
      notify.error('Refresh failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setRefreshing(false);
    }
  }

  async function join(id: string, name: string) {
    setJoiningId(id);
    const tid = `join-${id}`;
    notify.loading(`Connecting to ${name}`, { id: tid });
    try {
      const r = await bridge.request<{ ok: boolean; pid?: number }>('launcher.connect', { server: id });
      await refresh();
      notify.dismiss(tid);
      notify.success(`Launched vodka${r.pid ? ` (PID ${r.pid})` : ''}`, { description: `Session: ${name}` });
    } catch (e: unknown) {
      notify.dismiss(tid);
      notify.error('Join failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setJoiningId(null);
    }
  }

  return (
    <div>
      <SectionHead
        eyebrow="Directory"
        title="Servers"
        subtitle="Public directory, your favourites and local-dev entries land here."
      >
        <Button size="sm" variant="outline" onClick={doRefresh} disabled={refreshing}>
          {refreshing ? <Spinner /> : <RefreshCw />} Refresh
        </Button>
        <Button size="sm" onClick={() => notify.info('Server add dialog coming soon')}><Plus /> Add</Button>
      </SectionHead>

      <div className="flex items-center gap-2 mb-3">
        <div className="relative flex-1 max-w-sm">
          <Search size={13} className="absolute left-2.5 top-1/2 -translate-y-1/2 text-muted-foreground" />
          <input
            value={q}
            onChange={(e) => setQ(e.target.value)}
            placeholder="Search name, address, mode..."
            className="w-full h-8 pl-8 pr-3 rounded-md border border-input bg-background text-[13px] placeholder:text-muted-foreground focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-ring"
          />
        </div>
        <Button size="sm" variant={favFilter ? 'secondary' : 'ghost'} onClick={() => setFavFilter((v) => !v)} className="gap-1.5">
          <Star size={13} className={cn(favFilter && 'fill-current')} /> Favourites
        </Button>
        <div className="caption ml-auto">{filtered.length} / {servers.length}</div>
      </div>

      <Card>
        <CardContent className="p-0">
          <table className="w-full text-[13px]">
            <thead>
              <tr className="caption">
                <th className="text-left pl-5 pr-2 py-2.5 font-medium">Name</th>
                <th className="text-left px-2 py-2.5 font-medium">Address</th>
                <th className="text-left px-2 py-2.5 font-medium">Mode</th>
                <th className="text-left px-2 py-2.5 font-medium">Players</th>
                <th className="text-left px-2 py-2.5 font-medium">Ping</th>
                <th className="pr-5 py-2.5" />
              </tr>
            </thead>
            <tbody>
              {filtered.length === 0 && (
                <tr><td colSpan={6} className="px-5 py-10 text-center text-muted-foreground">
                  {servers.length === 0 ? 'No servers yet — the directory will populate here.' : 'No matches.'}
                </td></tr>
              )}
              {filtered.map((s) => (
                <tr key={s.id} className="border-t border-border/60 hover:bg-accent/40 transition-colors">
                  <td className="pl-5 pr-2 py-3">
                    <div className="flex items-center gap-2">
                      {s.favourite && <Star size={11} className="text-amber-400 fill-amber-400" />}
                      <span className="font-medium text-foreground">{s.name}</span>
                    </div>
                  </td>
                  <td className="px-2 py-3 font-mono text-[12px] text-muted-foreground">{s.address}:{s.port}</td>
                  <td className="px-2 py-3"><Badge variant="muted">{s.mode ?? 'freeroam'}</Badge></td>
                  <td className="px-2 py-3 tabular-nums">
                    <PlayerBar current={s.players ?? 0} capacity={s.capacity ?? 0} />
                  </td>
                  <td className="px-2 py-3 tabular-nums">
                    {s.ping_ms == null
                      ? <span className="text-muted-foreground">—</span>
                      : <Badge variant={s.ping_ms < 60 ? 'good' : s.ping_ms < 120 ? 'muted' : 'bad'}>{s.ping_ms} ms</Badge>}
                  </td>
                  <td className="pr-5 py-3 text-right">
                    <Button size="sm" onClick={() => join(s.id, s.name)} disabled={joiningId !== null}>
                      {joiningId === s.id ? <Spinner /> : <Play />} Join
                    </Button>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </CardContent>
      </Card>
    </div>
  );
}

function PlayerBar({ current, capacity }: { current: number; capacity: number }) {
  const pct = capacity > 0 ? Math.min(100, Math.round((current / capacity) * 100)) : 0;
  return (
    <div className="flex items-center gap-2 min-w-[90px]">
      <div className="h-1 flex-1 rounded-full bg-muted overflow-hidden">
        <div
          className={cn(
            'h-full rounded-full transition-all',
            pct < 70 ? 'bg-foreground/60' : pct < 95 ? 'bg-amber-400/80' : 'bg-rose-400/80',
          )}
          style={{ width: `${pct}%` }}
        />
      </div>
      <span className="text-[12px] text-muted-foreground tabular-nums">{current}/{capacity || '?'}</span>
    </div>
  );
}
