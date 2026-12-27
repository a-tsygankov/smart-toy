// The hosted toy's saves (web/README.md): the newest value per key, one at a
// time, each with the version it started from. The server refuses a save over a
// newer version (409), so a page left open on another phone cannot put its old
// toy over a newer one, or over a grown-up's edits (ADR 0008).

/** These belong together: when one changed elsewhere, this page's copies of all are old. */
const TOGETHER = ["brain.profile", "brain.talk", "brain.before_import"];

/**
 * o = { api: (path, init) => Promise<Response>,
 *      saved(key), failed(key, error), changed(): saved elsewhere, this page stops with those keys,
 *      flushed(keys): a round is over, delay: ms to wait for more }
 */
export class Saver {
  waiting = new Map(); // key -> bytes, or null to delete
  versions = new Map(); // key -> the server's version this page's copy follows
  stale = new Set(); // changed elsewhere since this page loaded: not saved from here any more
  #sent = new Map(); // key -> what this page sent last, as text
  #timer = 0;
  #busy = false;
  constructor(o) { this.o = o; }

  queue(key, bytes) {
    if (this.stale.has(key)) return;
    this.waiting.set(key, bytes);
    clearTimeout(this.#timer);
    this.#timer = setTimeout(() => this.flush(), this.o.delay ?? 400);
  }

  changedElsewhere(keys) {
    for (const key of keys.some((k) => TOGETHER.includes(k)) ? [...keys, ...TOGETHER] : keys) { this.stale.add(key); this.waiting.delete(key); }
    this.o.changed?.();
  }

  async flush() {
    clearTimeout(this.#timer);
    if (this.#busy) return; // the round under way takes these too
    this.#busy = true;
    try {
      while (this.waiting.size) {
        const items = [...this.waiting];
        this.waiting.clear();
        for (const [key, bytes] of items) {
          if (this.stale.has(key)) continue;
          try { if (await this.#save(key, bytes)) this.o.saved?.(key); }
          catch (e) { this.o.failed?.(key, e); }
        }
        this.o.flushed?.(items.map(([key]) => key));
      }
    } finally { this.#busy = false; }
  }

  async #save(key, bytes) {
    const before = this.#sent.get(key);
    this.#sent.set(key, bytes === null ? "" : new TextDecoder().decode(bytes));
    for (let again = false; ; again = true) {
      const r = await this.o.api("/api/storage/" + encodeURIComponent(key), {
        method: bytes === null ? "DELETE" : "PUT", ...(bytes === null ? {} : { body: bytes }),
        headers: { "content-type": "application/octet-stream", "x-base-updated": this.versions.get(key) ?? "" },
      });
      if (r.status === 409) {
        const now = await r.json();
        // The answer to an earlier save got lost: what is there is this page's own.
        if (!again && before !== undefined && before === now.text) { this.versions.set(key, now.updated); continue; }
        this.changedElsewhere([key]);
        return false;
      }
      if (!r.ok) throw new Error("HTTP " + r.status);
      this.versions.set(key, (await r.json()).updated ?? "");
      return true;
    }
  }
}
