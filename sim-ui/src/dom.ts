import { setHint, type Hint } from "./hint.js";

type Attrs = { hint?: Hint | undefined | null | false } & Record<string, string | number | boolean | undefined | null | Hint | ((e: never) => void)>;

/** Makes an element. `hint` is its popup hint; `on…` functions become listeners; true/false set or leave out an attribute. */
export function h<K extends keyof HTMLElementTagNameMap>(tag: K, attrs: Attrs = {}, ...children: (Node | string | null | undefined | false)[]): HTMLElementTagNameMap[K] {
  const el = document.createElement(tag), { hint, ...rest } = attrs;
  for (const [name, value] of Object.entries(rest)) {
    if (value === undefined || value === null || value === false) continue;
    if (typeof value === "function") el.addEventListener(name.slice(2), value as EventListener);
    else el.setAttribute(name, value === true ? "" : String(value));
  }
  for (const c of children) if (c || c === "") el.append(c);
  if (hint) setHint(el, hint);
  return el;
}

/** A button for what cannot be taken back: the first press asks, the second one within a few seconds does it. */
export function sureButton(label: string, hint: Hint, run: () => void): HTMLButtonElement {
  let timer: ReturnType<typeof setTimeout> | undefined;
  const calm = () => { clearTimeout(timer); timer = undefined; b.textContent = label; delete b.dataset.sure; };
  const b = h("button", { type: "button", class: "su-button", hint, onclick: () => {
    if (timer) { calm(); run(); return; }
    b.textContent = "Sure?";
    b.dataset.sure = "";
    timer = setTimeout(calm, 4000);
  }, onblur: calm }, label);
  return b;
}

const PATHS: Record<string, string> = {
  mic: "M12 3a3 3 0 0 0-3 3v5a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3ZM5.5 11a6.5 6.5 0 0 0 13 0M12 17.5V21M9 21h6",
  micOff: "M9 9v2a3 3 0 0 0 4.6 2.5M15 11V6a3 3 0 0 0-5.7-1.3M5.5 11a6.5 6.5 0 0 0 10.2 5.3M18.5 11a6.4 6.4 0 0 1-.6 2.7M12 17.5V21M9 21h6M4 4l16 16",
  stop: "M7 6h10a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1Z",
  restart: "M4 12a8 8 0 1 0 2.6-5.9M4 4v4.5h4.5",
  flag: "M6 21V4M6 5c4-2.5 7 2 12-.5v9C13 16 10 11.5 6 14",
  gear: "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5",
  help: "M9 9.2a3 3 0 1 1 4.3 2.7c-.9.5-1.3 1-1.3 2.1M12 17.5v.1M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Z",
  close: "M6 6l12 12M18 6 6 18",
  send: "M5 12h13M12.5 6l6 6-6 6",
  up: "M6 15l6-6 6 6",
  down: "M6 9l6 6 6-6",
  grow: "M14 4h6v6M20 4l-7 7M10 20H4v-6M4 20l7-7",
  shrink: "M20 10h-6V4M14 10l7-7M4 14h6v6M10 14l-7 7",
  plus: "M12 5v14M5 12h14",
  compare: "M4 5h7v14H4ZM13 5h7v14h-7M6.5 9h2M6.5 12h2M15.5 9h2M15.5 15h2",
  gauge: "M4.5 18a9 9 0 1 1 15 0M12 13l4-5M12 14.5a1.5 1.5 0 1 0 0-3 1.5 1.5 0 0 0 0 3Z",
  memory: "M12 7c-2-1.7-5-2-8-1.5v12c3-.5 6-.2 8 1.5 2-1.7 5-2 8-1.5v-12c-3-.5-6-.2-8 1.5ZM12 7v12",
};

export function icon(name: string): SVGSVGElement {
  const ns = "http://www.w3.org/2000/svg", svg = document.createElementNS(ns, "svg"), path = document.createElementNS(ns, "path");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.setAttribute("class", "su-icon");
  path.setAttribute("d", PATHS[name] ?? PATHS["help"]!);
  svg.append(path);
  return svg;
}

export const keep = {
  get(key: string): string | null { try { return localStorage.getItem(key); } catch { return null; } },
  /** False when there is no room, or no storage at all (a private window). */
  set(key: string, value: string): boolean { try { localStorage.setItem(key, value); return true; } catch { return false; } },
};

/** Characters as people count them: an emoji is one. */
export const countChars = (s: string): number => [...s].length;
