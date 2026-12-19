// Sidebar: compact nav rail. Lunar uses quiet nav — just labels, muted colour, active state
// is a darker accent background. No animated indicators.
import {
  Home,
  Server,
  HardDrive,
  User,
  Settings as SettingsIcon,
  Terminal,
  type LucideIcon,
} from 'lucide-react';
import { useAppStore, type Page } from '@/store/useAppStore';
import { cn } from '@/lib/utils';

interface Item {
  page: Page;
  label: string;
  icon: LucideIcon;
  dev?: boolean;
  caption?: string;
}

const items: Item[] = [
  { page: 'home',          label: 'Home',          icon: Home },
  { page: 'servers',       label: 'Servers',       icon: Server },
  { page: 'installations', label: 'Installations', icon: HardDrive },
  { page: 'account',       label: 'Account',       icon: User },
  { page: 'settings',      label: 'Settings',      icon: SettingsIcon },
  { page: 'developer',     label: 'Developer',     icon: Terminal, dev: true },
];

export function Sidebar() {
  const page = useAppStore((s) => s.page);
  const setPage = useAppStore((s) => s.setPage);
  const connection = useAppStore((s) => s.state.connection);
  const dev = useAppStore((s) => s.state.settings.developer_mode);
  const clientAvailable = useAppStore((s) => s.state.client_available);

  const connTone =
    connection.state === 'connected' ? 'bg-emerald-400' :
    connection.state === 'idle'      ? 'bg-muted-foreground/40' :
    connection.state === 'failed' || connection.state === 'disconnected' ? 'bg-rose-400' :
    'bg-amber-400';

  return (
    <aside className="w-[220px] shrink-0 border-r border-border bg-card/40 flex flex-col">
      <div className="px-3 py-2">
        <div className="caption px-2 pt-2 pb-1">Navigation</div>
        {items.filter((i) => !i.dev || dev).map((item) => {
          const active = page === item.page;
          return (
            <button
              key={item.page}
              onClick={() => setPage(item.page)}
              className={cn(
                'w-full flex items-center gap-2.5 px-3 py-1.5 my-0.5 text-[13px] rounded-md transition-colors',
                active
                  ? 'bg-accent text-foreground'
                  : 'text-muted-foreground hover:text-foreground hover:bg-accent/50',
              )}
            >
              <item.icon size={15} className="opacity-80" />
              <span>{item.label}</span>
              {item.caption && <span className="caption ml-auto">{item.caption}</span>}
            </button>
          );
        })}
      </div>

      <div className="flex-1" />

      <div className="border-t border-border p-3">
        <div className="caption px-1 pb-2">Status</div>
        <div className="flex items-center gap-2 text-[12px]">
          <span className={cn('h-1.5 w-1.5 rounded-full', connTone)} />
          <span className="text-foreground/80 capitalize">{connection.state.replace(/_/g, ' ')}</span>
        </div>
        <div className="flex items-center gap-2 text-[12px] mt-1.5">
          <span className={cn('h-1.5 w-1.5 rounded-full', clientAvailable ? 'bg-emerald-400' : 'bg-rose-400')} />
          <span className="text-muted-foreground">
            trinim-client · {clientAvailable ? 'ready' : 'missing'}
          </span>
        </div>
      </div>
    </aside>
  );
}
