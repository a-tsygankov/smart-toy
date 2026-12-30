// Passes the microphone's sound on to the page as it comes, until the page
// sends anything back: returning false lets the browser throw it away.
registerProcessor("toy-tap", class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.port.onmessage = () => { this.over = true; };
  }
  process([input]) {
    if (this.over) return false;
    if (input[0]?.length) this.port.postMessage(input[0].slice());
    return true;
  }
});
