import { useState } from 'react';
import { Check, Loader2 } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Switch } from '@/components/ui/switch';
import { SectionHead } from '@/components/ui/section-head';
import { Badge } from '@/components/ui/badge';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';
import { cn } from '@/lib/utils';

type SavedState = 'idle' | 'saving' | 'saved' | 'error';

export function Settings() {
  const settings = useAppStore((s) => s.state.settings);
  const refresh = useAppStore((s) => s.refresh);
  const [savedByKey, setSavedByKey] = useState<Record<string, SavedState>>({});

  async function set(key: string, value: unknown, label: string, prev: boolean) {
    setSavedByKey((s) => ({ ...s, [key]: 'saving' }));
    try {
      await bridge.request('launcher.settings', { [key]: value });
      await refresh();
      setSavedByKey((s) => ({ ...s, [key]: 'saved' }));
      notify.success(`${label} ${value ? 'on' : 'off'}`, {
        description: prev === value ? 'No change.' : `Was ${prev ? 'on' : 'off'}, now ${value ? 'on' : 'off'}.`,
      });
      setTimeout(() => setSavedByKey((s) => ({ ...s, [key]: 'idle' })), 1200);
    } catch (e: unknown) {
      setSavedByKey((s) => ({ ...s, [key]: 'error' }));
      notify.error(`Failed to save ${label}`, { description: e instanceof Error ? e.message : String(e) });
    }
  }

  return (
    <div>
      <SectionHead eyebrow="Preferences" title="Settings" subtitle="Saved locally to AppData. Takes effect immediately." />

      <Card>
        <CardContent className="p-0 divide-y divide-border">
          <ToggleRow
            title="Developer mode"
            desc="Show the Developer page and extra diagnostics in the console."
            checked={!!settings.developer_mode}
            onChange={(v) => set('developer_mode', v, 'Developer mode', !!settings.developer_mode)}
            saved={savedByKey.developer_mode}
          />
          <ToggleRow
            title="Reduce motion"
            desc="Minimise page transitions and animated indicators across the launcher."
            checked={!!settings.reduce_motion}
            onChange={(v) => set('reduce_motion', v, 'Reduce motion', !!settings.reduce_motion)}
            saved={savedByKey.reduce_motion}
          />
        </CardContent>
      </Card>

      <div className="mt-4 text-[12px] text-muted-foreground flex items-center gap-2">
        <Badge variant="muted">AppData</Badge>
        <code className="font-mono text-foreground/70">%APPDATA%\TriniM\launcher-state.json</code>
      </div>
    </div>
  );
}

function ToggleRow({ title, desc, checked, onChange, saved }:
  { title: string; desc: string; checked: boolean; onChange: (v: boolean) => void; saved?: SavedState }) {
  return (
    <div className="flex items-start justify-between p-5 gap-6">
      <div className="flex-1">
        <div className="flex items-center gap-2">
          <div className="text-[14px] font-medium">{title}</div>
          <SavedIndicator state={saved ?? 'idle'} />
        </div>
        <div className="text-[12.5px] text-muted-foreground mt-0.5 max-w-prose">{desc}</div>
      </div>
      <Switch checked={checked} onCheckedChange={onChange} />
    </div>
  );
}

function SavedIndicator({ state }: { state: SavedState }) {
  return (
    <span
      className={cn(
        'inline-flex items-center gap-1 text-[11px] font-medium transition-opacity',
        state === 'idle' && 'opacity-0',
        state === 'saving' && 'text-muted-foreground',
        state === 'saved'  && 'text-emerald-400',
        state === 'error'  && 'text-rose-400',
      )}
    >
      {state === 'saving' && <><Loader2 size={11} className="animate-spin" /> Saving</>}
      {state === 'saved'  && <><Check    size={11} /> Saved</>}
      {state === 'error'  && 'Error'}
    </span>
  );
}
