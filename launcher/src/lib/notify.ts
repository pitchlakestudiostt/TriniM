// Notification helpers. Wraps sonner so every call site writes the same shape of
// user-visible feedback: a title, a short description, and the right tone.
//
// Three families:
//   notify.info / .success / .warn / .error  — fire-and-forget for atomic facts.
//   notify.promise(prom, {...})              — tracks an async op: loading → ok/err.
//   notify.action(title, {label, onClick})   — adds a button for things like "Undo".
import { toast } from 'sonner';

type Common = { description?: string; duration?: number; id?: string | number };

function compose(opts?: Common) {
  return { description: opts?.description, duration: opts?.duration, id: opts?.id };
}

export const notify = {
  info:    (title: string, opts?: Common) => toast(title, compose(opts)),
  success: (title: string, opts?: Common) => toast.success(title, compose(opts)),
  warn:    (title: string, opts?: Common) => toast.warning(title, compose(opts)),
  error:   (title: string, opts?: Common) => toast.error(title, compose(opts)),
  loading: (title: string, opts?: Common) => toast.loading(title, compose(opts)),
  dismiss: (id?: string | number) => toast.dismiss(id),

  action(title: string, opts: { description?: string; label: string; onClick: () => void; duration?: number }) {
    return toast(title, {
      description: opts.description,
      duration: opts.duration ?? 7000,
      action: { label: opts.label, onClick: opts.onClick },
    });
  },
};
