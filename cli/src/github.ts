// GitHub through its own program, gh, which holds the person's sign-in.
import { ask, me, Trouble, which } from "./base.ts";

export function api<T>(path: string, args: string[] = []): T {
  if (!which("gh")) throw new Trouble(`This needs GitHub's program, gh. ${me("doctor")} says how to install it.`);
  const r = ask("gh", ["api", path, ...args], { timeoutMs: 60_000 });
  if (!r.ok) throw new Trouble(`GitHub refused: ${(r.err.trim().split("\n").pop() ?? "").slice(0, 300)}\nIf you are not signed in: gh auth login`);
  return (r.out.trim() ? JSON.parse(r.out) : {}) as T;
}
