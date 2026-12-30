# TinyASR as a second way to listen

Approved by the owner on December 29, 2026.

**Why.** The hosted page sends a child's voice to Google or Apple, and some browsers have no such service. The desktop simulator needs a 490 MB download to listen. [TinyASR](https://github.com/dkaraush/tinyasr) (Telegram, Apache-2.0) is a 32 MB model for Russian, English and Ukrainian that runs on the device.

**Goals.** Listening with TinyASR in `toy-sim` and on the hosted page, in Russian and English. Sound never leaves the device.

**Not now.** `toy-sim-rs`, words shown while the child talks, a language detector, replacing the defaults.

**Approaches.**
1. *Its own library beside sherpa-onnx, chosen by a setting* (picked): one engine for both simulators and the smallest download. The desktop library has to be compiled, which needs Rust.
2. *Convert the model for sherpa-onnx*: no Rust, but there is no ready conversion, and the hosted page would need a second runtime.
3. *Make it the default everywhere*: too early, nobody compared it on children's speech.

**Desktop.** `--stt tinyasr`; `auto` still prefers Parakeet and takes TinyASR when only that is installed. `get-stt --tinyasr` fetches the pinned source and model and compiles the library into `.toy-sim/stt/tinyasr`.

**Hosted page.** A *Listening* setting: *Browser*, or *TinyASR (on this device)*. The browser stays the default where it can listen. The model is served by our own Worker, in two parts, because Cloudflare allows 25 MB a file. CI downloads the pinned files, checks their SHA-256 and hears three spoken clips with them. Where TinyASR is only the last resort, its 36 MB wait for the first press.

**Both listen by the same rules.**
- TinyASR is told one language, the toy's own.
- Its speech detector misses a word with no quiet before it, so silence is put around the sound, and an empty answer is tried again with other amounts.
- Nothing heard in the toy's language: the other one is tried, and counts from two words up. Half or more of a Russian answer in Latin letters: it is heard again in English. If the Russian answer had Cyrillic words too, English counts only when it asks for the language ("speak English", "in English"): "Смотрю YouTube" is Russian, and English makes "Smart through YouTube" of it. So "говори по-русски" and "speak English" work from either language.
