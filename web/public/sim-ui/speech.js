// The browser's speech recognition behind a talk button. Browsers end a
// recognition when they like (Safari after a short pause, all of them after an
// error), repeat words between results, and deliver the last words late.
const tidy = (s) => s.replace(/\s+/g, " ").trim();
/** The words of one recognition. Phones often repeat everything so far in each new result. */
export function joinResults(parts) {
    let all = "";
    for (const raw of parts) {
        const part = tidy(raw);
        if (!part)
            continue;
        const a = all.toLowerCase(), b = part.toLowerCase();
        if (b.length > a.length && b.startsWith(a))
            all = part;
        else
            all = tidy(all + " " + part);
    }
    return all;
}
const FATAL = new Set(["not-allowed", "service-not-allowed", "audio-capture", "language-not-supported"]);
/** One turn, however many recognitions the browser makes of it. */
export class SpeechTurn {
    o;
    confidence = -1;
    restarts = 0;
    done = [];
    current = "";
    rec = null;
    stopping = false;
    fatal = false;
    settle = null;
    emptyEnds = 0;
    timer;
    constructor(o) {
        this.o = o;
        this.listen();
    }
    get words() { return tidy([...this.done, this.current].join(" ")); }
    /** Stops listening; resolves with the words once the last ones came. */
    stop() {
        this.stopping = true;
        clearTimeout(this.timer);
        if (!this.rec)
            return Promise.resolve(this.words);
        return new Promise((resolve) => {
            let timer;
            this.settle = () => {
                clearTimeout(timer);
                this.settle = null;
                resolve(this.words);
            };
            timer = setTimeout(() => { const rec = this.rec; this.settle?.(); this.drop(rec); }, this.o.lastWordsMs ?? 1500);
            try {
                this.rec.stop();
            }
            catch {
                this.settle();
            }
        });
    }
    cancel() {
        this.stopping = true;
        clearTimeout(this.timer);
        this.drop(this.rec);
        this.settle?.();
    }
    drop(rec) {
        if (!rec)
            return;
        rec.onresult = rec.onerror = rec.onend = null;
        this.rec = null;
        try {
            rec.abort();
        }
        catch { /* already over */ }
    }
    listen() {
        const rec = this.o.create();
        this.rec = rec;
        rec.lang = this.o.lang;
        rec.interimResults = true;
        rec.continuous = true;
        rec.onresult = (e) => {
            const parts = [];
            for (let i = 0; i < e.results.length; i++)
                parts.push(e.results[i]?.[0]?.transcript ?? "");
            const words = joinResults(parts);
            this.confidence = e.results[e.results.length - 1]?.[0]?.confidence ?? -1;
            if (words === this.current)
                return;
            this.current = words;
            this.o.onWords(this.words);
        };
        rec.onerror = (e) => {
            if (FATAL.has(e.error))
                this.fatal = true;
            if (e.error !== "aborted" && !(e.error === "no-speech" && !this.stopping))
                this.o.onError(e.error);
        };
        rec.onend = () => {
            if (this.rec !== rec)
                return;
            this.rec = null;
            this.emptyEnds = this.current ? 0 : this.emptyEnds + 1;
            if (this.current)
                this.done.push(this.current);
            this.current = "";
            if (this.stopping || this.fatal || this.emptyEnds > 5)
                this.settle?.();
            else {
                // The browser gave up while the button is still on: listen again.
                ++this.restarts;
                this.timer = setTimeout(() => { if (!this.stopping)
                    this.listen(); }, this.emptyEnds > 1 ? 250 : 0);
            }
        };
        try {
            rec.start();
        }
        catch (e) {
            this.rec = null;
            this.fatal = true;
            this.o.onError(String(e));
        }
    }
}
