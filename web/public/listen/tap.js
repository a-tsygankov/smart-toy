// Passes the microphone's sound on to the page as it comes.
registerProcessor("toy-tap", class extends AudioWorkletProcessor {
  process([input]) {
    if (input[0]?.length) this.port.postMessage(input[0].slice());
    return true;
  }
});
