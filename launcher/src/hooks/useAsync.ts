// A one-shot async action hook. Tracks pending state so buttons can disable + show a
// spinner while work is in-flight, and exposes the last error if it matters.
import { useCallback, useRef, useState } from 'react';

export function useAsync<Args extends unknown[], R>(fn: (...args: Args) => Promise<R>) {
  const [pending, setPending] = useState(false);
  const [error, setError] = useState<Error | null>(null);
  const latest = useRef(0);

  const run = useCallback(async (...args: Args): Promise<R | undefined> => {
    const tag = ++latest.current;
    setPending(true);
    setError(null);
    try {
      const result = await fn(...args);
      if (tag === latest.current) setPending(false);
      return result;
    } catch (e: unknown) {
      if (tag === latest.current) {
        setError(e instanceof Error ? e : new Error(String(e)));
        setPending(false);
      }
      throw e;
    }
  }, [fn]);

  return { run, pending, error };
}
