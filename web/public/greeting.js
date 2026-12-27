// A page may not play sound before the first click, so the toy's own voice
// greets unheard. This keeps the greeting and says it at the first click,
// unless that click already does something with the toy.
// No DOM here; tested in web/test/greeting.test.mjs.

export class Greeting {
  /** say(text): false when the toy is busy; it is asked again. */
  constructor(say) { Object.assign(this, { say, text: "", due: false, over: false }); }
  /** The toy said this and nobody could hear it. Only the first line is the greeting. */
  unheard(text) { if (!this.over) this.text ||= text; }
  click() { if (!this.over) { this.due = !!this.text; this.over = !this.due; } }
  /** The child talks, types or wants quiet. */
  cancel() { this.over = true; this.due = false; }
  /** Every tick. */
  step() { if (this.due && this.say(this.text)) this.cancel(); }
}
