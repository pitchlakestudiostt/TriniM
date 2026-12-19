import { useState } from 'react';
import { Terminal, Loader2 } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { SectionHead } from '@/components/ui/section-head';
import { bridge, type LauncherMethod } from '@/lib/bridge';
import { notify } from '@/lib/notify';

const PROBES: LauncherMethod[] = [
  'launcher.state',
  'launcher.detect_vodka',
  'launcher.detect_game',
  'launcher.hardware',
  'launcher.diagnostics',
  'launcher.servers',
];

export function Developer() {
  const [last, setLast] = useState<{ method: string; text: string; ms: number } | null>(null);
  const [running, setRunning] = useState<LauncherMethod | null>(null);

  async function run(method: LauncherMethod) {
    setRunning(method);
    const t0 = performance.now();
    try {
      const r = await bridge.request(method);
      const ms = Math.round(performance.now() - t0);
      const text = typeof r === 'string' ? r : JSON.stringify(r, null, 2);
      setLast({ method, text, ms });
      notify.success(method, { description: `Returned in ${ms} ms` });
    } catch (e: unknown) {
      const ms = Math.round(performance.now() - t0);
      const text = e instanceof Error ? e.message : String(e);
      setLast({ method, text, ms });
      notify.error(method, { description: text });
    } finally {
      setRunning(null);
    }
  }

  return (
    <div>
      <SectionHead eyebrow="Diagnostics" title="Developer" subtitle="Probe the native backend. Output is live — nothing is cached." />

      <Card className="mb-4">
        <CardContent className="p-5">
          <div className="caption mb-2">Bridge probes</div>
          <div className="flex flex-wrap gap-2">
            {PROBES.map((m) => (
              <Button key={m} size="sm" variant="outline" onClick={() => run(m)} disabled={running !== null}>
                {running === m ? <Loader2 size={12} className="animate-spin" /> : <Terminal />} {m}
              </Button>
            ))}
          </div>
        </CardContent>
      </Card>

      {last && (
        <Card>
          <CardContent className="p-0">
            <div className="flex items-center justify-between px-5 py-3 border-b border-border">
              <div className="caption">Last call · {last.ms} ms</div>
              <div className="text-[12px] font-mono text-foreground/80">{last.method}</div>
            </div>
            <pre className="p-5 text-[11.5px] font-mono text-foreground/80 whitespace-pre-wrap max-h-[420px] overflow-auto leading-relaxed">{last.text}</pre>
          </CardContent>
        </Card>
      )}
    </div>
  );
}
