// What a simulator tells the interface, and what the interface asks of it.
// Nothing here knows a particular device: the simulator supplies the words.
import type { Hint } from "./hint.js";

/** Colour of an indicator. `active`: in use right now (a live microphone). */
export type Level = "ok" | "warn" | "bad" | "idle" | "active";

/** One indicator of the health strip, which stays in view at all times. */
export interface HealthItem {
  id: string;
  label: string;
  value: string;
  level: Level;
  /** What the indicator and its value mean, for its popup hint. */
  hint?: Hint;
  /** 0..1 draws a level bar (microphone loudness). */
  meter?: number;
  /** Lines shown when the indicator is opened. */
  details?: string[];
  /** A button under the details; `onHealthAction` gets the indicator's id. */
  action?: string;
  actionHint?: Hint;
  /** More buttons after it; `onHealthAction` gets the button's id as well. */
  actions?: { id: string; label: string; hint?: Hint }[];
}

/** `device`: the simulated device; `person`: who talks to it; `note`: the simulator's own remark. */
export type Role = "device" | "person" | "note";

export interface ChatLine {
  id: string;
  role: Role;
  who: string;
  text: string;
  /** Small print: where the line came from. */
  meta?: string;
  /** Set once the line has a mark: the topic's label. */
  marked?: string;
  /** False when the simulator no longer knows the line well enough to mark it. */
  markable?: boolean;
}

/** `hint`: what this choice means; the popup hint of its list shows it. */
export interface Choice { value: string; label: string; hint?: Hint }

export interface Setting {
  id: string;
  label: string;
  hint?: Hint;
  kind: "select" | "toggle" | "range" | "button" | "link" | "info";
  value?: string | number | boolean;
  options?: Choice[];
  min?: number;
  max?: number;
  step?: number;
  unit?: string;
  href?: string;
  disabled?: boolean;
}

export interface SettingGroup {
  id: string;
  title: string;
  hint?: Hint;
  open?: boolean;
  items: Setting[];
}

export interface HelpSection {
  title: string;
  open?: boolean;
  /** Pairs of a control or key and what it does. */
  items: [string, string][];
}

/** A reason or subject for a mark. */
export interface MarkTopic {
  id: string;
  label: string;
  hint?: Hint;
  /** Which lines it can be used for; `none`: a mark about no line. */
  on: (Role | "none")[];
  /** Offers the "better line" box. */
  better?: boolean;
  /** The note may stay empty. */
  noteOptional?: boolean;
}

export interface MarkDraft {
  /** Its id is "" when the conversation no longer has the line: only the words are left. */
  line: ChatLine | null;
  topic: string;
  note: string;
  better: string;
  /** JPEG data URL of the whole window as it was when Mark was pressed, or "". */
  windowShot: string;
  /** When Mark was pressed, ISO: a draft can be sent much later. */
  at: string;
}

export type TalkPhase = "idle" | "holding" | "latched" | "finishing" | "closing";

export interface TalkTiming {
  /** A press shorter than this starts listening until the next press. */
  tapMs: number;
  /** After the release, listen at least this long... */
  tailMinMs: number;
  /** ...then until nothing new was heard for this long... */
  quietMs: number;
  /** ...but never longer than this after the release. */
  tailMaxMs: number;
  /** A turn ends by itself after this long. */
  maxMs: number;
}

/** What the talk button does in this simulator. */
export interface TalkHost {
  begin(): void;
  /** The turn is over: send what was heard. The button waits for the promise. */
  end(): void | Promise<void>;
  /** The turn is thrown away (Stop). */
  cancel(): void;
}

export interface SimUiCallbacks {
  onText(text: string): void;
  onStop(): void;
  onMute(muted: boolean): void;
  onRestart(): void;
  onSetting(id: string, value: string | number | boolean): void;
  /** Resolves with the words to confirm it; a rejection keeps the form open. */
  onMark(draft: MarkDraft): Promise<string>;
  onHealthAction?(id: string, action?: string): void;
}

export interface SimUiOptions extends SimUiCallbacks {
  title: string;
  version: string;
  /** Prefix of this page's keys in localStorage. */
  storageKey: string;
  talk: TalkHost;
  timing?: Partial<TalkTiming>;
  topics: MarkTopic[];
  help: HelpSection[];
  textPlaceholder: string;
  restartHint: Hint;
  /** Who the lines in the conversation belong to. */
  roleHints?: Partial<Record<Role, Hint>>;
  noteMax: number;
  /** More sheets, each with a button in the header. */
  sheets?: { id: string; title: string; hint: Hint; icon: string; content: HTMLElement; /** As wide as the window allows, for tables. */ wide?: boolean; onOpen?(): void }[];
}
