import { useState } from 'react';
import { FolderOpen, Rocket, HardDrive, CheckCircle2, AlertCircle, RefreshCcw, type LucideIcon } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Spinner } from '@/components/ui/spinner';
import { SectionHead } from '@/components/ui/section-head';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';

interface VodkaInfo { path?: string; version?: string; has_launcher?: boolean }

export function Installations() {
  const game = useAppStore((s) => s.state.local.game);
  const refresh = useAppStore((s) => s.refresh);
  const [scanning, setScanning] = useState(false);
  const [picking, setPicking] = useState<null | 'vodka' | 'game'>(null);

  async function detect() {
    setScanning(true);
    const id = `detect-${Date.now()}`;
    notify.loading('Scanning well-known locations', { id, description: 'Videos, Downloads, Desktop, ProgramFiles…' });
    try {
      const vodka = await bridge.request<VodkaInfo>('launcher.detect_vodka');
      await bridge.request('launcher.detect_game');
      await refresh();
      notify.dismiss(id);
      if (vodka.path) {
        notify.success('vodka detected', { description: `${vodka.path}${vodka.version ? ` · v${vodka.version}` : ''}` });
      } else {
        notify.warn('vodka not found', { description: 'Use "Choose folder" to point at your vodka-win64 directory.' });
      }
    } catch (e: unknown) {
      notify.dismiss(id);
      notify.error('Detection failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setScanning(false);
    }
  }

  async function pick(kind: 'vodka' | 'game') {
    setPicking(kind);
    try {
      const r = await bridge.request<{ ok: boolean; path?: string; reason?: string }>('launcher.pick_folder', { kind });
      await refresh();
      if (r.ok && r.path) {
        notify.success(`${kind === 'vodka' ? 'VODKA' : 'Game'} folder set`, { description: r.path });
      } else {
        notify.info('No folder picked');
      }
    } catch (e: unknown) {
      notify.error(`${kind} pick failed`, { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setPicking(null);
    }
  }

  return (
    <div>
      <SectionHead
        eyebrow="Setup"
        title="Installations"
        subtitle="Point TriniM at your vodka build and your own copy of the game."
      >
        <Button size="sm" variant="outline" onClick={detect} disabled={scanning}>
          {scanning ? <Spinner /> : <RefreshCcw />}
          {scanning ? 'Scanning' : 'Re-detect'}
        </Button>
      </SectionHead>

      <div className="grid gap-3 md:grid-cols-2">
        <InstallCard
          icon={Rocket}
          title="VODKA runtime"
          description="Skuza's Xbox Series → PC compatibility wrapper. We spawn it with the right args at Join time."
          path={game?.vodka_path}
          version={game?.vodka_version}
          onPick={() => pick('vodka')}
          pickLabel="Choose vodka folder"
          pickBusy={picking === 'vodka'}
        />
        <InstallCard
          icon={HardDrive}
          title="Game executable"
          description="Your own copy of the Xbox Series title. TriniM never ships or verifies game files — you provide them."
          path={game?.game_path}
          version={game?.game_version}
          onPick={() => pick('game')}
          pickLabel="Choose game folder"
          pickBusy={picking === 'game'}
        />
      </div>

      <Card className="mt-4">
        <CardContent className="p-5">
          <div className="caption mb-2">Why two folders</div>
          <p className="text-[13px] text-muted-foreground leading-relaxed max-w-prose">
            vodka's launcher runs <code className="text-foreground/80 font-mono text-[12px]">vodka.exe run &lt;game.exe&gt; --execute --console series-s</code>.
            We replicate that call verbatim, but drop <code className="text-foreground/80 font-mono text-[12px]">TriniHook.dll</code> into <code className="text-foreground/80 font-mono text-[12px]">&lt;vodka&gt;\mods\</code> first. vodka's own loader
            picks it up, our hook comes online inside the game process, and the companion client attaches via a named pipe.
          </p>
        </CardContent>
      </Card>
    </div>
  );
}

function InstallCard({
  icon: Icon, title, description, path, version, onPick, pickLabel, pickBusy,
}: {
  icon: LucideIcon;
  title: string;
  description: string;
  path?: string;
  version?: string;
  onPick: () => void;
  pickLabel: string;
  pickBusy?: boolean;
}) {
  const ok = !!path;
  return (
    <Card>
      <CardContent className="p-5">
        <div className="flex items-start justify-between mb-3">
          <div className="flex items-center gap-2.5">
            <div className="h-8 w-8 rounded-md border border-border grid place-items-center bg-accent/40">
              <Icon size={15} className="text-foreground/80" />
            </div>
            <div>
              <div className="text-[14px] font-medium">{title}</div>
              {version && <div className="caption pt-0.5">v{version}</div>}
            </div>
          </div>
          <Badge variant={ok ? 'good' : 'bad'} className="gap-1">
            {ok ? <CheckCircle2 size={10} /> : <AlertCircle size={10} />}
            {ok ? 'Detected' : 'Missing'}
          </Badge>
        </div>

        <p className="text-[12.5px] text-muted-foreground leading-relaxed mb-3">{description}</p>

        <div className="rounded-md border border-border bg-background/50 px-3 py-2 mb-3">
          <div className="caption mb-1">Path</div>
          <div className="text-[12px] font-mono text-foreground/80 truncate">
            {path ?? '—'}
          </div>
        </div>

        <Button size="sm" variant="outline" onClick={onPick} disabled={pickBusy} className="w-full">
          {pickBusy ? <Spinner /> : <FolderOpen />} {pickBusy ? 'Opening picker' : pickLabel}
        </Button>
      </CardContent>
    </Card>
  );
}
