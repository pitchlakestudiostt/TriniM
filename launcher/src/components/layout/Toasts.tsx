// Sonner's Toaster, styled to match our tokens. No DIY toasts anywhere — every notify.*
// call ends up here.
import { Toaster } from 'sonner';
import { useAppStore } from '@/store/useAppStore';

export function Toasts() {
  const reduceMotion = useAppStore((s) => s.state.settings.reduce_motion);
  return (
    <Toaster
      position="bottom-right"
      richColors
      closeButton
      expand
      visibleToasts={4}
      duration={reduceMotion ? 2500 : 4200}
      theme="dark"
      toastOptions={{
        classNames: {
          toast: 'bg-popover text-popover-foreground border border-border rounded-md shadow-sm text-[13px]',
          title: 'font-medium',
          description: 'text-muted-foreground text-[12px] mt-0.5',
          actionButton: 'bg-primary text-primary-foreground rounded px-2 py-1 text-[12px]',
          cancelButton: 'bg-muted text-muted-foreground rounded px-2 py-1 text-[12px]',
          error:   '!border-rose-500/40    !text-rose-100   !bg-rose-950/50',
          success: '!border-emerald-500/40 !text-emerald-50 !bg-emerald-950/40',
          warning: '!border-amber-500/40   !text-amber-50   !bg-amber-950/40',
          info:    '!border-border         !text-foreground !bg-popover',
        },
      }}
    />
  );
}
