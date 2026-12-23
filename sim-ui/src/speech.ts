// The browser's speech recognition behind a talk button. Browsers end a
// recognition when they like (Safari after a short pause, all of them after an
// error), repeat words between results, and deliver the last words late.

interface RecognitionAlternative { transcript: string; confidence: number }
interface RecognitionResult { readonly length: number; readonly isFinal: boolean; [i: number]: RecognitionAlternative }
interface RecognitionEvent { results: ArrayLike<RecognitionResult> }
export interface Recognition {
  lang: string;
  interimResults: boolean;
  continuous: boolean;
  onresult: ((e: RecognitionEvent) => void) | null;
  onerror: ((e: { error: string }) => void) | null;
  onend: (() => void) | null;
  start(): void;
  stop(): void;
  abort(): void;
}

const tidy = (s: string) => s.replace(/\s+/g, " ").trim();

/** The words of one recognition. Phones often repeat everything so far in each new result. */
export function joinResults(parts: string[]): string {
  let all = "";
  for (const raw of parts) {
    const part = tidy(raw);
    if (!part) continue;
    const a = all.toLowerCase(), b = part.toLowerCase();
    if (b.length > a.length && b.startsWith(a)) all = part;
    else all = tidy(all + " " + part);
  }
  return all;
}

export interface SpeechTurnOptions {
  create: () => Recognition;
  lang: string;
  /** The words so far, each time they change. */
  onWords(words: string): void;
  onError(error: string): void;
  /** How long to wait for the last words after stopping, ms. */
  lastWordsMs?: number;
}

const FATAL = new Set(["not-allowed", "service-not-allowed", "audio-capture", "language-not-supported"]);

/** One turn, however many recognitions the browser makes of it. */
export class SpeechTurn {
  confidence = -1;
  restarts = 0;
  private done: string[] = [];
  private current = "";
  private rec: Recognition | null = null;
  private stopping = false;
  private fatal = false;
  private settle: (() => void) | null = null;
  private emptyEnds = 0;
  private timer: ReturnType<typeof setTimeout> | undefined;

  constructor(private readonly o: SpeechTurnOptions) { this.listen(); }

  get words(): string { return tidy([...this.done, this.current].join(" ")); }

  /** Stops listening; resolves with the words once the last ones came. */
  stop(): Promise<string> {
    this.stopping = true;
    clearTimeout(this.timer);
    if (!this.rec) return Promise.resolve(this.words);
    return new Promise((resolve) => {
      let timer: ReturnType<typeof setTimeout>;
      this.settle = () => {
        clearTimeout(timer);
        this.settle = null;
        resolve(this.words);
      };
      timer = setTimeout(() => { const rec = this.rec; this.settle?.(); this.drop(rec); }, this.o.lastWordsMs ?? 1500);
      try { this.rec!.stop(); } catch { this.settle(); }
    });
  }

  cancel(): void {
    this.stopping = true;
    clearTimeout(this.timer);
    this.drop(this.rec);
    this.settle?.();
  }

  private drop(rec: Recognition | null): void {
    if (!rec) return;
    rec.onresult = rec.onerror = rec.onend = null;
    this.rec = null;
    try { rec.abort(); } catch { /* already over */ }
  }

  private listen(): void {
    const rec = this.o.create();
    this.rec = rec;
    rec.lang = this.o.lang;
    rec.interimResults = true;
    rec.continuous = true;
    rec.onresult = (e) => {
      const parts: string[] = [];
      for (let i = 0; i < e.results.length; i++) parts.push(e.results[i]?.[0]?.transcript ?? "");
      const words = joinResults(parts);
      this.confidence = e.results[e.results.length - 1]?.[0]?.confidence ?? -1;
      if (words === this.current) return;
      this.current = words;
      this.o.onWords(this.words);
    };
    rec.onerror = (e) => {
      if (FATAL.has(e.error)) this.fatal = true;
      if (e.error !== "aborted" && !(e.error === "no-speech" && !this.stopping)) this.o.onError(e.error);
    };
    rec.onend = () => {
      if (this.rec !== rec) return;
      this.rec = null;
      this.emptyEnds = this.current ? 0 : this.emptyEnds + 1;
      if (this.current) this.done.push(this.current);
      this.current = "";
      if (this.stopping || this.fatal || this.emptyEnds > 5) this.settle?.();
      else {
        // The browser gave up while the button is still on: listen again.
        ++this.restarts;
        this.timer = setTimeout(() => { if (!this.stopping) this.listen(); }, this.emptyEnds > 1 ? 250 : 0);
      }
    };
    try { rec.start(); } catch (e) {
      this.rec = null;
      this.fatal = true;
      this.o.onError(String(e));
    }
  }
}
