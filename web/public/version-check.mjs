// Network-only UI version check for installed PWAs. No dependencies; works in
// browsers and in Node (tests pass a fake fetcher, storage and target).

const versionKey = v => `${v.ui}+${v.build ?? ''}`;

// Compare dotted numeric versions ("1.10.0" > "1.9.3"). Returns -1, 0 or 1,
// or null when either side is not purely numeric.
export function compareVersions(a, b) {
  const parse = v => (/^\d+(\.\d+)*$/.test(v) ? v.split('.').map(Number) : null);
  const x = parse(a), y = parse(b);
  if (!x || !y) return null;
  for (let i = 0; i < Math.max(x.length, y.length); i++) {
    const d = (x[i] ?? 0) - (y[i] ?? 0);
    if (d) return Math.sign(d);
  }
  return 0;
}

// Fetch the deployed version manifest and compare it with the bundled one.
// Never throws: offline, timeout, HTTP errors and malformed manifests all give
// {status:'unavailable'}, so a failed check can never block launch.
// kind: 'newer' | 'rollback' | 'rebuild' (same ui, different build) | 'changed' (non-numeric versions).
export async function checkUiVersion({current, url, fetcher = globalThis.fetch, onUpdate = () => {}, timeoutMs = 5000}) {
  let remote;
  const controller = typeof AbortController === 'function' ? new AbortController() : null;
  const timer = controller && timeoutMs > 0 ? setTimeout(() => controller.abort(), timeoutMs) : null;
  try {
    const target = new URL(url, globalThis.location?.href ?? 'https://localhost/');
    target.searchParams.set('_version_check', String(Date.now()));
    const response = await fetcher(target.href, {cache: 'no-store', credentials: 'same-origin', signal: controller?.signal});
    if (!response.ok) return {status: 'unavailable'};
    remote = await response.json();
    if (!remote || typeof remote.ui !== 'string' || !remote.ui || typeof current?.ui !== 'string') return {status: 'unavailable'};
  } catch {
    return {status: 'unavailable'};
  } finally {
    if (timer) clearTimeout(timer);
  }
  const buildDiffers = typeof remote.build === 'string' && typeof current.build === 'string' && remote.build !== current.build;
  if (remote.ui === current.ui && !buildDiffers) return {status: 'current', remote};
  const order = compareVersions(remote.ui, current.ui);
  const kind = order === 1 ? 'newer' : order === -1 ? 'rollback' : order === 0 ? 'rebuild' : 'changed';
  onUpdate(remote, kind);
  return {status: 'update', remote, kind};
}

// Run checkUiVersion on startup, on return to the foreground and on reconnect,
// with one check in flight at a time and a reload-loop guard.
//
// Call markUpdateReload(remote) right before reloading to apply an update. If
// the page comes back still reporting the same mismatch, the check returns
// {status:'stuck'} and calls onStuck instead of onUpdate, so the app can show
// "update could not be applied" rather than reloading forever.
// Returns {check, markUpdateReload, stop}.
export function watchUiVersion({
  current, url, onUpdate = () => {}, onStuck = () => {}, fetcher, timeoutMs,
  storage = globalThis.sessionStorage, target = globalThis, doc = globalThis.document,
  isOnline = () => globalThis.navigator?.onLine !== false, storageKey = 'ui-update-reload',
}) {
  let inFlight = null;
  const read = () => { try { return storage?.getItem(storageKey); } catch { return null; } };
  const write = v => { try { v == null ? storage?.removeItem(storageKey) : storage?.setItem(storageKey, v); } catch { /* private mode */ } };

  const safely = (fn, ...args) => { try { fn(...args); } catch (error) { console.error(error); } };
  const check = () => {
    if (inFlight) return inFlight;
    if (doc && doc.visibilityState === 'hidden') return Promise.resolve({status: 'skipped'});
    if (!isOnline()) return Promise.resolve({status: 'unavailable'});
    inFlight = checkUiVersion({current, url, fetcher, timeoutMs}).then(result => {
      if (result.status === 'current') write(null);
      if (result.status === 'update') {
        if (read() === versionKey(result.remote)) {
          result = {...result, status: 'stuck'};
          safely(onStuck, result.remote, result.kind);
        } else {
          safely(onUpdate, result.remote, result.kind);
        }
      }
      return result;
    }).finally(() => { inFlight = null; });
    return inFlight;
  };

  const onVisible = () => { if (!doc || doc.visibilityState === 'visible') check(); };
  doc?.addEventListener?.('visibilitychange', onVisible);
  target?.addEventListener?.('online', check);
  target?.addEventListener?.('pageshow', check);
  check();

  return {
    check,
    markUpdateReload: remote => write(versionKey(remote)),
    stop() {
      doc?.removeEventListener?.('visibilitychange', onVisible);
      target?.removeEventListener?.('online', check);
      target?.removeEventListener?.('pageshow', check);
    },
  };
}
