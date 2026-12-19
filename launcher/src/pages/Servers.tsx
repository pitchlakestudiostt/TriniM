import { useEffect, useMemo, useState } from 'react';
import { Play, Star, RefreshCw, Search, Plus, Trash2, Globe, Network, Download } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Spinner } from '@/components/ui/spinner';
import { SectionHead } from '@/components/ui/section-head';
import { Dialog, DialogContent, DialogDescription, DialogFooter, DialogHeader, DialogTitle } from '@/components/ui/dialog';
import { cn } from '@/lib/utils';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';

type ProbeInfo = {
  ok: boolean;
  host?: string;
  port?: number;
  error?: string;
  info?: {
    hostname?: string; players?: number; capacity?: number;
    mode?: string; game?: string; protocol?: string; description?: string;
  };
};

export function Servers() {
  const servers  = useAppStore((s) => s.state.servers);
  const refresh  = useAppStore((s) => s.refresh);
  const [q, setQ] = useState('');
  const [favFilter, setFavFilter] = useState(false);
  const [joiningId, setJoiningId] = useState<string | null>(null);
  const [refreshing, setRefreshing] = useState(false);
  const [addOpen, setAddOpen] = useState(false);
  const [browseOpen, setBrowseOpen] = useState(false);

  // Background re-probe every 30 s so player counts aren't stale.
  useEffect(() => {
    const t = setInterval(() => { bridge.request('launcher.refresh').then(() => refresh()).catch(() => {}); }, 30000);
    return () => clearInterval(t);
  }, [refresh]);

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
    notify.loading('Probing servers', { id });
    try {
      const r = await bridge.request<{ ok: boolean; updated: number }>('launcher.refresh');
      await refresh();
      notify.dismiss(id);
      notify.success('Directory refreshed', { description: `${r.updated} server${r.updated === 1 ? '' : 's'} responded` });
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

  async function remove(id: string, name: string) {
    try {
      await bridge.request('launcher.remove_server', { id });
      await refresh();
      notify.success(`Removed ${name}`);
    } catch (e: unknown) {
      notify.error('Remove failed', { description: e instanceof Error ? e.message : String(e) });
    }
  }

  return (
    <div>
      <SectionHead
        eyebrow="Directory"
        title="Servers"
        subtitle="Add a TriniM server by its address — the launcher probes it and keeps player counts fresh."
      >
        <Button size="sm" variant="outline" onClick={doRefresh} disabled={refreshing}>
          {refreshing ? <Spinner /> : <RefreshCw />} Refresh
        </Button>
        <Button size="sm" variant="outline" onClick={() => setBrowseOpen(true)}>
          <Network /> Browse directory
        </Button>
        <Button size="sm" onClick={() => setAddOpen(true)}><Plus /> Add server</Button>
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
                <tr><td colSpan={6} className="px-5 py-12 text-center text-muted-foreground">
                  {servers.length === 0
                    ? <>No servers yet. <button onClick={() => setAddOpen(true)} className="underline text-foreground">Add one</button> by its address.</>
                    : 'No matches.'}
                </td></tr>
              )}
              {filtered.map((s) => (
                <tr key={s.id} className="border-t border-border/60 hover:bg-accent/40 transition-colors group">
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
                  <td className="pr-5 py-3 text-right space-x-1">
                    <Button size="sm" variant="ghost" className="opacity-0 group-hover:opacity-100 h-7 w-7 p-0"
                            onClick={() => remove(s.id, s.name)} title="Remove">
                      <Trash2 size={12} />
                    </Button>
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

      <AddServerDialog     open={addOpen}    onOpenChange={setAddOpen} />
      <BrowseDirectoryDialog open={browseOpen} onOpenChange={setBrowseOpen} />
    </div>
  );
}

type DirectoryServer = {
  id: string;
  hostname: string;
  description?: string;
  host: string;
  port: number;
  mode?: string;
  game?: string;
  capacity?: number;
  players?: number;
  protocol?: string;
};

function BrowseDirectoryDialog({ open, onOpenChange }: { open: boolean; onOpenChange: (v: boolean) => void }) {
  const refresh = useAppStore((s) => s.refresh);
  const [url,  setUrl]  = useState('http://127.0.0.1:30200');
  const [list, setList] = useState<DirectoryServer[] | null>(null);
  const [busy, setBusy] = useState(false);
  const [err,  setErr]  = useState<string | null>(null);
  const [addingId, setAddingId] = useState<string | null>(null);

  useEffect(() => {
    if (!open) { setList(null); setErr(null); setBusy(false); setAddingId(null); }
  }, [open]);

  async function doFetch() {
    const u = url.trim(); if (!u) return;
    setBusy(true); setErr(null); setList(null);
    try {
      const r = await bridge.request<{ ok: boolean; error?: string; servers?: DirectoryServer[] }>(
        'launcher.directory_fetch', { url: u, timeout_ms: 5000 });
      if (r.ok) setList(r.servers ?? []);
      else setErr(r.error ?? 'fetch failed');
    } catch (e: unknown) {
      setErr(e instanceof Error ? e.message : String(e));
    } finally {
      setBusy(false);
    }
  }

  async function addOne(sv: DirectoryServer) {
    setAddingId(sv.id);
    try {
      await bridge.request('launcher.add_server', {
        address: `${sv.host}:${sv.port}`,
        name: sv.hostname,
      });
      await refresh();
      notify.success(`Added ${sv.hostname}`);
    } catch (e: unknown) {
      notify.error('Add failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setAddingId(null);
    }
  }

  return (
    <Dialog open={open} onOpenChange={onOpenChange}>
      <DialogContent className="max-w-2xl">
        <DialogHeader>
          <DialogTitle>Browse directory</DialogTitle>
          <DialogDescription>
            Point the launcher at a <code className="font-mono text-foreground/80">trinim-directory</code>
            service. It'll pull every server that announced itself in the last 90 s.
          </DialogDescription>
        </DialogHeader>

        <div className="flex gap-2">
          <input
            value={url}
            onChange={(e) => setUrl(e.target.value)}
            onKeyDown={(e) => { if (e.key === 'Enter') doFetch(); }}
            placeholder="http://directory.example.com:30200"
            className="flex-1 h-9 px-3 rounded-md border border-input bg-background text-[13px] font-mono placeholder:text-muted-foreground focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-ring"
          />
          <Button size="sm" variant="outline" onClick={doFetch} disabled={busy || !url.trim()}>
            {busy ? <Spinner /> : <Download />} Fetch
          </Button>
        </div>

        {err && (
          <Card>
            <CardContent className="p-3 text-[12.5px]">
              <Badge variant="bad">fetch failed</Badge>
              <div className="mt-1 text-muted-foreground font-mono text-[11.5px]">{err}</div>
            </CardContent>
          </Card>
        )}

        {list !== null && !err && (
          <div className="rounded-md border border-border max-h-[380px] overflow-auto">
            {list.length === 0 && (
              <div className="p-8 text-center text-muted-foreground text-[13px]">
                No live servers.
              </div>
            )}
            <table className="w-full text-[13px]">
              <tbody>
                {list.map((sv) => (
                  <tr key={sv.id} className="border-b border-border/60 last:border-b-0">
                    <td className="px-3 py-2.5">
                      <div className="font-medium">{sv.hostname}</div>
                      <div className="text-[11.5px] text-muted-foreground font-mono">{sv.host}:{sv.port}</div>
                      {sv.description && <div className="text-[11.5px] text-muted-foreground mt-0.5 line-clamp-1">{sv.description}</div>}
                    </td>
                    <td className="px-3 py-2.5 tabular-nums"><Badge variant="muted">{sv.mode ?? 'freeroam'}</Badge></td>
                    <td className="px-3 py-2.5 tabular-nums text-[12px] text-muted-foreground">
                      {sv.players ?? 0}/{sv.capacity ?? '?'}
                    </td>
                    <td className="pr-3 py-2.5 text-right">
                      <Button size="sm" onClick={() => addOne(sv)} disabled={addingId !== null}>
                        {addingId === sv.id ? <Spinner /> : <Plus />} Add
                      </Button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}

        <DialogFooter>
          <Button variant="outline" onClick={() => onOpenChange(false)}>Close</Button>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  );
}

function PlayerBar({ current, capacity }: { current: number; capacity: number }) {
  const pct = capacity > 0 ? Math.min(100, Math.round((current / capacity) * 100)) : 0;
  return (
    <div className="flex items-center gap-2 min-w-[90px]">
      <div className="h-1 flex-1 rounded-full bg-muted overflow-hidden">
        <div
          className={cn('h-full rounded-full transition-all',
            pct < 70 ? 'bg-foreground/60' : pct < 95 ? 'bg-amber-400/80' : 'bg-rose-400/80',
          )}
          style={{ width: `${pct}%` }}
        />
      </div>
      <span className="text-[12px] text-muted-foreground tabular-nums">{current}/{capacity || '?'}</span>
    </div>
  );
}

function AddServerDialog({ open, onOpenChange }: { open: boolean; onOpenChange: (v: boolean) => void }) {
  const refresh = useAppStore((s) => s.refresh);
  const [address, setAddress] = useState('');
  const [name,    setName]    = useState('');
  const [probe,   setProbe]   = useState<ProbeInfo | null>(null);
  const [probing, setProbing] = useState(false);
  const [adding,  setAdding]  = useState(false);

  useEffect(() => {
    if (!open) { setAddress(''); setName(''); setProbe(null); setProbing(false); setAdding(false); }
  }, [open]);

  async function doProbe() {
    const a = address.trim(); if (!a) return;
    setProbing(true);
    setProbe(null);
    try {
      const r = await bridge.request<ProbeInfo>('launcher.probe_server', { address: a, timeout_ms: 3000 });
      setProbe(r);
      if (r.ok && !name) setName(r.info?.hostname ?? '');
    } catch (e: unknown) {
      setProbe({ ok: false, error: e instanceof Error ? e.message : String(e) });
    } finally {
      setProbing(false);
    }
  }

  async function doAdd() {
    const a = address.trim(); if (!a) return;
    setAdding(true);
    try {
      await bridge.request('launcher.add_server', { address: a, name: name.trim() || probe?.info?.hostname });
      await refresh();
      notify.success('Server added');
      onOpenChange(false);
    } catch (e: unknown) {
      notify.error('Add failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setAdding(false);
    }
  }

  return (
    <Dialog open={open} onOpenChange={onOpenChange}>
      <DialogContent>
        <DialogHeader>
          <DialogTitle>Add a TriniM server</DialogTitle>
          <DialogDescription>
            Enter <code className="font-mono text-foreground/80">host:port</code> — your VPS address or
            a private IPv4. The launcher opens a short TCP probe to verify the server is live.
          </DialogDescription>
        </DialogHeader>

        <div className="grid gap-3">
          <label className="text-[12px] font-medium">Address</label>
          <div className="flex gap-2">
            <input
              value={address}
              onChange={(e) => setAddress(e.target.value)}
              onKeyDown={(e) => { if (e.key === 'Enter') doProbe(); }}
              placeholder="203.0.113.10:30120"
              className="flex-1 h-9 px-3 rounded-md border border-input bg-background text-[13px] font-mono placeholder:text-muted-foreground focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-ring"
            />
            <Button size="sm" variant="outline" onClick={doProbe} disabled={probing || !address.trim()}>
              {probing ? <Spinner /> : <Globe />} Probe
            </Button>
          </div>

          <label className="text-[12px] font-medium">Display name (optional)</label>
          <input
            value={name}
            onChange={(e) => setName(e.target.value)}
            placeholder="My TriniM server"
            className="h-9 px-3 rounded-md border border-input bg-background text-[13px] placeholder:text-muted-foreground focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-ring"
          />

          {probe && (
            <Card className="mt-1">
              <CardContent className="p-3 text-[12.5px]">
                {probe.ok && probe.info ? (
                  <div className="space-y-1">
                    <div className="flex items-center justify-between">
                      <span className="font-medium">{probe.info.hostname}</span>
                      <Badge variant="good">online</Badge>
                    </div>
                    <div className="grid grid-cols-3 gap-2 text-muted-foreground">
                      <div>mode: <span className="text-foreground">{probe.info.mode ?? 'freeroam'}</span></div>
                      <div>players: <span className="text-foreground tabular-nums">{probe.info.players ?? 0}/{probe.info.capacity ?? '?'}</span></div>
                      <div>proto: <span className="text-foreground font-mono">{probe.info.protocol ?? 'trinim/0.1'}</span></div>
                    </div>
                    {probe.info.description && <div className="text-muted-foreground mt-1">{probe.info.description}</div>}
                  </div>
                ) : (
                  <div>
                    <Badge variant="bad">probe failed</Badge>
                    <div className="mt-1 text-muted-foreground font-mono text-[11.5px]">{probe.error}</div>
                  </div>
                )}
              </CardContent>
            </Card>
          )}
        </div>

        <DialogFooter>
          <Button variant="outline" onClick={() => onOpenChange(false)}>Cancel</Button>
          <Button onClick={doAdd} disabled={adding || !address.trim()}>
            {adding ? <Spinner /> : <Plus />} Add
          </Button>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  );
}
