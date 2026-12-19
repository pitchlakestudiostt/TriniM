import { useState } from 'react';
import { LogIn, LogOut, UserCircle2 } from 'lucide-react';
import { Card, CardContent } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Spinner } from '@/components/ui/spinner';
import { SectionHead } from '@/components/ui/section-head';
import { useAppStore } from '@/store/useAppStore';
import { bridge } from '@/lib/bridge';
import { notify } from '@/lib/notify';

export function Account() {
  const account = useAppStore((s) => s.state.account);
  const refresh = useAppStore((s) => s.refresh);
  const [busy, setBusy] = useState<null | 'in' | 'out'>(null);
  const signedIn = account.state === 'signed_in';

  async function act(action: 'sign-in' | 'sign-out') {
    setBusy(action === 'sign-in' ? 'in' : 'out');
    try {
      await bridge.request('launcher.account', { action });
      await refresh();
      notify.success(action === 'sign-in' ? 'Signed in' : 'Signed out');
    } catch (e: unknown) {
      notify.error(action === 'sign-in' ? 'Sign in failed' : 'Sign out failed', { description: e instanceof Error ? e.message : String(e) });
    } finally {
      setBusy(null);
    }
  }

  return (
    <div>
      <SectionHead eyebrow="Identity" title="Account" />
      <Card>
        <CardContent className="p-5">
          <div className="flex items-center gap-4">
            <div className="h-12 w-12 rounded-full border border-border grid place-items-center bg-accent/50">
              <UserCircle2 size={24} className="text-muted-foreground" />
            </div>
            <div className="flex-1 min-w-0">
              <div className="flex items-center gap-2">
                <div className="text-[15px] font-medium truncate">{account.display_name ?? 'Not signed in'}</div>
                <Badge variant={signedIn ? 'good' : 'muted'}>{account.state.replace(/_/g, ' ')}</Badge>
              </div>
              {account.email && <div className="text-[12px] font-mono text-muted-foreground mt-0.5">{account.email}</div>}
            </div>
            <div className="flex gap-2">
              {signedIn
                ? <Button variant="outline" onClick={() => act('sign-out')} disabled={busy !== null}>
                    {busy === 'out' ? <Spinner /> : <LogOut />} Sign out
                  </Button>
                : <Button onClick={() => act('sign-in')} disabled={busy !== null}>
                    {busy === 'in' ? <Spinner /> : <LogIn />} Sign in
                  </Button>}
            </div>
          </div>
        </CardContent>
      </Card>
    </div>
  );
}
