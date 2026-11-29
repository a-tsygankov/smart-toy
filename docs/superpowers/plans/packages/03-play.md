# P03 · Dialogue, perception and games

**Own** house/play/{dialogue,asr,tts,vision,games}.py, content/{en,ru}/, tests/play/, benchmarks/speech/. Consume committed turns and return proposals tagged with source turn and revision. P02 owns writes. Deliver deterministic adapters first, then optional local inference on Ubuntu.

### 1. Ship the same character in two languages

- [ ] Define transcribe(audio, locale) → transcript with alternatives; speak(text, voice_profile) → audio; observe(jpeg) → color or unknown; respond(turn, approved_context) → reply and fact proposals. Add language, accent, pace, pronunciation overrides and character preset to the versioned voice profile. Fall back to a cached line if a voice disappears.
- [ ] Implement introduction, toy naming, preference change, joke recall and explicit stop with a scripted state machine. Keep “went to the moon” in the story world. Preserve family nickname attribution and invented phrases verbatim when confirmed.
- [ ] Add an optional local Ollama dialogue adapter with bounded context, output schema and timeouts. Keep model output outside the write and command paths. Use local canned repair lines for uncertainty, unavailable models and requests for an adult. Test that medical text never enters prompts.
- [ ] Run python -m pytest tests/play -k dialogue with deterministic providers. Verify a corrected Cyrillic nickname and no playback after a stop.

### 2. Deliver four small games and benchmark real providers

- [ ] Age 2 echo/tap, age 3 karaoke gap, age 4 collaborative joke, age 5 continuing story. Each has start, prompt, tap/voice response, replay, skip and stop. Track age band, content version, voluntary replay and explicit favorite. Ship licensed or project-created audio with timestamps, attribution and hash.
- [ ] Benchmark whisper.cpp multilingual vs Vosk for scoped Russian intents. Audition Piper/Silero plus prerecorded performer lines. Compare the same utterances in quiet, with music and near a moving servo. Report exact names, silence false positives and p50/p95 response times with hardware/model versions. Use a pronunciation dictionary before commissioning training.
- [ ] Run OpenCV color matching on one shutter-authorized JPEG. Discard by default. Test dim, mixed colors and ambiguous objects. Track no-camera fallback as a game outcome.
- [ ] Run python -m pytest tests/play and the repeatable benchmark CLI python -m benchmarks.speech --manifest benchmarks/speech/synthetic.json. Report measured figures separately from target-age evidence. Hardware acoustic tests belong to P06.
