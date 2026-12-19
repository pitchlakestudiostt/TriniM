// Custom title bar (Tauri `decorations: false`). Lean: thin height, flat buttons, no
// decoration beyond a hairline border at the bottom.
import { getCurrentWindow } from '@tauri-apps/api/window';
import { Minus, Square, X, Copy } from 'lucide-react';
import { useEffect, useState } from 'react';
import { cn } from '@/lib/utils';

export function TitleBar() {
  const win = getCurrentWindow();
  const [maximised, setMaximised] = useState(false);

  useEffect(() => {
    win.isMaximized().then(setMaximised);
    const un = win.onResized(() => win.isMaximized().then(setMaximised));
    return () => { un.then((f) => f()); };
  }, [win]);

  return (
    <header
      data-tauri-drag-region
      className="h-9 shrink-0 border-b border-border bg-background flex items-center select-none"
    >
      <div data-tauri-drag-region className="px-3 flex items-center gap-2">
        <span className="h-4 w-4 rounded-sm bg-primary grid place-items-center text-[10px] font-bold text-primary-foreground">T</span>
        <span className="text-[12px] font-medium tracking-wide text-foreground/80">TriniM</span>
      </div>
      <div data-tauri-drag-region className="flex-1" />
      <div className="flex items-center h-full">
        <WinButton onClick={() => win.minimize()}><Minus size={13} /></WinButton>
        <WinButton onClick={() => win.toggleMaximize()}>
          {maximised ? <Copy size={11} /> : <Square size={11} />}
        </WinButton>
        <WinButton danger onClick={() => win.close()}><X size={13} /></WinButton>
      </div>
    </header>
  );
}

function WinButton({ children, onClick, danger }: React.PropsWithChildren<{ onClick: () => void; danger?: boolean }>) {
  return (
    <button
      type="button"
      onClick={onClick}
      className={cn(
        'h-9 w-12 inline-flex items-center justify-center text-muted-foreground transition-colors',
        'hover:bg-accent hover:text-foreground',
        danger && 'hover:bg-destructive hover:text-destructive-foreground',
      )}
    >
      {children}
    </button>
  );
}
