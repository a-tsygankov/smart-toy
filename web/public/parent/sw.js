// Parent app service worker (ADR 0008). Only the page's own static files are
// cached, as an offline fallback; private API answers (the child's profile,
// memories, marks, history) never are. The network always comes first, so a
// new version is picked up at once; the page offers the reload itself so
// unsaved edits are not lost.
const VERSION = "parent-0.7.1";
const SHELL = ["/parent/", "/parent/parent.js", "/parent/model.js", "/parent/ops.js", "/parent/toy-file.js", "/toy-state.js", "/parent/parent.css", "/toy-hints.js", "/sim-ui/hint.js", "/sim-ui/hints.js", "/sim-ui/dom.js", "/style.css", "/favicon.svg"];

self.addEventListener("install", (e) => {
  e.waitUntil(caches.open(VERSION).then((c) => c.addAll(SHELL)).catch(() => {}));
});

self.addEventListener("activate", (e) => {
  e.waitUntil(
    caches.keys()
      .then((keys) => Promise.all(keys.filter((k) => k !== VERSION).map((k) => caches.delete(k))))
      .then(() => self.clients.claim()),
  );
});

self.addEventListener("message", (e) => { if (e.data === "skip-waiting") self.skipWaiting(); });

self.addEventListener("fetch", (e) => {
  const url = new URL(e.request.url);
  if (e.request.method !== "GET" || url.origin !== location.origin || !SHELL.includes(url.pathname)) return;
  e.respondWith(
    fetch(e.request, { cache: "no-store" })
      .then((r) => {
        if (r.ok) {
          const copy = r.clone();
          caches.open(VERSION).then((c) => c.put(e.request, copy));
        }
        return r;
      })
      .catch(() => caches.match(e.request).then((r) => r ?? Response.error())),
  );
});
