#include "sim_support.hpp"

#include "toy/brain/age.hpp"
#include "toy/brain/moment.hpp"
#include "toy/core/goggle_eye.hpp"
#include "toy/core/plush_face.hpp"
#include "toy/core/text.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>

namespace toy::sim {

// ---------------------------------------------------------------- presets
const std::vector<Preset>& presets() {
    static const std::vector<Preset> p = {
        {"gc9a01", {240, 240, hal::DisplayShape::Round}, "Waveshare 1.28in GC9A01 round LCD (XIAO toy plan)"},
        {"amoled175", {466, 466, hal::DisplayShape::Round}, "Waveshare ESP32-S3 AMOLED 1.75in round (bench board)"},
        {"st7789", {240, 320, hal::DisplayShape::Rectangle}, "2.0in ST7789 240x320 rectangle"},
        {"square240", {240, 240, hal::DisplayShape::Rectangle}, "1.3/1.54in 240x240 square"},
        {"pi-hdmi", {480, 320, hal::DisplayShape::Rectangle}, "3.5in 480x320 Pi screen"},
        {"round480", {480, 480, hal::DisplayShape::Round}, "480x480 round, the sharpest"},
    };
    return p;
}

void printUsage(const char* prog) {
    std::printf(
        "Usage: %s [options]\n\n"
        "Display\n"
        "  --preset NAME            display preset (see below)\n"
        "  --width N --height N     resolution in pixels (default 480x480; 240x240 headless and\n"
        "                           in the classic window)\n"
        "  --size WxH               same, in one argument\n"
        "  --shape round|rect       panel shape (default round)\n"
        "  --classic-window         the earlier window instead of the page shared with the\n"
        "                           browser simulator (toy/README.md)\n"
        "  --ui-port N              the page's port on this PC (default 8770, or any free one)\n"
        "  --no-open                serve the page without opening a window for it\n"
        "  --scale N                zoom of the classic window (default 2)\n"
        "  --face plush|classic|eye face art (default plush; G in the window switches;\n"
        "                           eye = the goggle eye with info/text panels, I cycles them)\n"
        "  --seed N                 headless: vary the jokes and wordings (repeatable for one N)\n"
        "  --now 2026-12-23T08:10   pretend it is this local time (greetings follow the clock)\n"
        "  --scenarios all|list|IDS|send  play written conversations and exit: every line, answer,\n"
        "                           time and check is kept in <storage>/runs (ADR 0014)\n"
        "                           and on the server (--cloud-marks); send: only send those\n"
        "                           the server does not have yet\n"
        "  --scenario-llm LIST      with these models: gemini, groq/<model>, toy (the usual\n"
        "                           order) or script (default: script)\n"
        "  --scenario-repeat N      each one N times; --scenario-file F, --scenario-out DIR\n"
        "  --scenario-every-turn    ask the model even when the rules are sure\n"
        "  --list-models            print the models every provider offers this computer, one\n"
        "                           provider/model a line, best first, and exit; asks only for\n"
        "                           the lists, which costs nothing\n"
        "  --scenario-patient       wait up to a minute for an answer (always in a story)\n"
        "  --scenario-off mark|written|ask  a reply the story cannot go on from: mark it and\n"
        "                           go on, put the story's own answer in its place, or ask\n"
        "                           here (ADR 0020; default mark)\n"
        "  --calm                   no idle moods, bits or tiredness (Shift+J in the window)\n"
        "  --hands-free on|off      songs listen without a squeeze in their gaps and fill in\n"
        "                           a forgotten word quickly (default on; off headless)\n"
        "  --duplex on|off          talk without a squeeze: the toy pauses between phrases,\n"
        "                           listens while it talks with its own voice filtered out,\n"
        "                           and stops for the child (ADR 0011; default on when speech\n"
        "                           recognition is installed; off headless)\n"
        "  --echo DB                headless: the microphone hears the speaker this loud (-12)\n"
        "  --face-gallery FILE      write a PNG of the face in every mood and mouth shape\n"
        "                           (at the --preset / --size panel) and exit\n"
        "Audio\n"
        "  --mic device|tone|silence   microphone source (default device; headless: tone)\n"
        "  --mic-wav FILE           use a WAV file as the microphone (16-bit PCM)\n"
        "  --tone HZ                tone frequency for --mic tone (default 440)\n"
        "  --speaker-wav FILE       also record the speaker to a WAV file\n"
        "  --no-sound               do not open the PC speaker\n"
        "  --rate HZ                sample rate (default 16000)\n"
        "  --volume PERCENT         speaker volume 0..100 (default 70); with --device it is\n"
        "                           sent to the board, which caps it at its own maximum\n"
        "Other\n"
        "  --script FILE            timed events (see toy/README.md)\n"
        "  --headless               no window or sound card; virtual clock\n"
        "  --duration MS            stop after MS (headless default: script end + 1000)\n"
        "  --screenshot FILE.png    headless: save the last frame\n"
        "  --storage DIR            persistent storage folder (default .toy-sim; '' = memory)\n"
        "  --camera-jpeg FILE       image returned by camera captures\n"
        "  --status                 print status changes to stdout\n"
        "Device mode (an ESP32 round display as the toy's face, ears and voice)\n"
        "  --device                 wait for a front device on ws://<this PC>:8765/v1/device;\n"
        "                           (the window does this anyway, see --no-device; it then\n"
        "                           broadcasts its name, address and status every second)\n"
        "                           its mic feeds speech recognition and it plays the voice\n"
        "  --device-port N          TCP port (default 8765; 0 = any free port)\n"
        "  --device-token TEXT      pairing token the device must send (default: none)\n"
        "  --device-name TEXT       name the device shows (default: this PC's name)\n"
        "  --device-style NAME      face the device draws: eye|plush|classic (default eye,\n"
        "                           the minion eye)\n"
        "  --no-discovery           no UDP beacon on port 47800 (give the device the address)\n"
        "  --no-device              a window does not offer itself to devices at all\n"
        "  --keep-display           do not resize the simulated panel to the device's\n"
        "  --laptop-speaker         also play the voice on this PC (for a device without a\n"
        "                           speaker): with a device linked it still streams to it and\n"
        "                           the PC plays each part when the device does (its real\n"
        "                           latency); with none linked it crosses a model of the Wi-Fi\n"
        "                           link and the device's speaker buffer\n"
        "  --link-latency MS        model: one-way link delay (default 40)\n"
        "  --link-jitter MS         model: extra random delay per audio frame, 0..MS (default 20)\n"
        "  --link-stalls N          model: TCP retransmit stalls (120-300 ms) per minute (default 2)\n"
        "  --no-link-sim            no model: with no device linked the PC plays straight away\n"
        "Brain\n"
        "  --brain intro|parrot     introduction scenario (default) or play turns back\n"
        "  --lang ru|en             language the toy starts in (default ru)\n"
        "  --voice auto|system|babble|none|ID\n"
        "                           toy voice: a voice id from --list-voices (Piper,\n"
        "                           Supertonic 3, Windows voices; saved for next time),\n"
        "                           the OS voice, a synthetic babble, or captions only\n"
        "                           (default auto: the saved choice; headless: babble).\n"
        "                           In the window V / Shift+V and F4 change it\n"
        "  --pitch N                raise (+) or lower (-) every voice by N semitones,\n"
        "                           -4..12 (default 3: a little cartoonish; 0: as is);\n"
        "                           saved. In the window [ and ] change it\n"
        "  --list-voices            print the voices this PC can use and exit\n"
        "  --tts-dir DIR            where get-tts put the neural voices (default .toy-sim/tts)\n"
        "  --say TEXT               speak TEXT with the chosen voice (--lang), save it to\n"
        "                           --speaker-wav if given, print the timing and exit\n"
        "  --sing N|list            sing song N of --lang's songs with the chosen voice (the\n"
        "                           name in a birthday song is Маша / Sasha), save it to\n"
        "                           --speaker-wav if given, print the timing and exit\n"
        "  --singer auto|voice      who sings: auto = the DiffSinger voicebank if get-sing\n"
        "                           downloaded it (else the speaking voice), voice = always\n"
        "                           the speaking voice put onto the tune (headless: voice)\n"
        "  --sing-dir DIR           the DiffSinger voicebank (default .toy-sim/sing/Chiaki)\n"
        "  --sing-gender G          the voicebank's gender input, -1..1: -0.42 sounds like\n"
        "                           a boy, 0 as recorded (default)\n"
        "  --forget                 forget the child's profile before starting\n"
        "  --show-memory            print what the toy remembers about the child and the\n"
        "                           grown-up's marks (from --storage) and exit; F3 and F6\n"
        "                           show them in the window\n"
        "  --export-state FILE      save everything the toy in --storage knows to one file\n"
        "                           (facts, games, dates, marks) and exit\n"
        "  --import-state FILE      replace what the toy in --storage knows with such a file\n"
        "                           and exit; close the simulator first\n"
        "  --import-dates keep|now  keep every date (default), or move them all as if the\n"
        "                           file had been saved just now\n"
        "  --band 2|3-4|5-6|7-8|9-10|auto\n"
        "                           pin the age band the toy talks in, whatever the age\n"
        "                           (saved with the profile); auto follows the age again.\n"
        "                           In the window B cycles it\n"
        "  --stt auto|sherpa|tinyasr|typed\n"
        "                           speech recognition on the microphone: sherpa-onnx with\n"
        "                           Parakeet v3, the small TinyASR, or typed words only\n"
        "                           (default auto: sherpa, else tinyasr, whichever\n"
        "                           toy/tools/get-stt has downloaded; headless: typed)\n"
        "  --stt-dir DIR            where get-stt put lib/, model/ and tinyasr/\n"
        "                           (default .toy-sim/stt)\n"
        "  --llm auto|off           understand the child with an LLM: the free tiers of\n"
        "                           Groq, Cloudflare Workers AI, OpenRouter, Gemini, then a\n"
        "                           local model (llama-server or Ollama, toy/tools/get-llm),\n"
        "                           falling back provider by provider and then to the\n"
        "                           offline script (default auto; headless: off)\n"
        "  --llm-order LIST         providers to try, in order (default groq,cloudflare,\n"
        "                           openrouter,gemini,llamacpp,ollama; local = llamacpp,ollama)\n"
        "  --llm-local auto|off|URL local model servers: auto = llama-server on :8080 and\n"
        "                           Ollama on :11434 when running; off = online only; URL =\n"
        "                           another OpenAI-compatible server (TOY_LLAMACPP_URL,\n"
        "                           TOY_OLLAMA_URL, TOY_LOCAL_LLM_MODEL also work)\n"
        "  --secrets FILE           API keys file, read instead of the usual two:\n"
        "                           cloud-secrets.local.env (see --cloud-secrets), then\n"
        "                           setup-secrets.local.ps1 in the working folder or above;\n"
        "                           environment variables win\n"
        "  --cloud-marks on|off|auto  send new marks and recorded runs to the hosted\n"
        "                           simulator's D1 database\n"
        "                           (default auto: on in the window, off headless); marks\n"
        "                           that cannot be sent wait in <storage>/cloud-marks-outbox.jsonl\n"
        "  --perf-log on|off|auto   write processor load, memory, turn times and every model\n"
        "                           request to <storage>/perf, a file a day, kept 90 days\n"
        "                           (default auto: on in the window, off headless)\n"
        "  --cloud-secrets FILE     Cloudflare credentials (default cloud-secrets.local.env\n"
        "                           in the working folder: CLOUDFLARE_ACCOUNT_ID,\n"
        "                           CLOUDFLARE_API_TOKEN with D1 Edit, optional D1_DATABASE_ID),\n"
        "                           and language model keys such as GEMINI_API_KEY\n"
        "  --cloud-db ID            D1 database id (default: smart-toy-sim)\n"
        "  --export-marks           send every mark saved in --storage (also those made before\n"
        "                           --cloud-marks existed) to the D1 database once and exit;\n"
        "                           safe to repeat: a mark already there is not stored again\n\n"
        "Presets:\n",
        prog);
    for (const auto& p : presets())
        std::printf("  %-10s %dx%d %-5s %s\n", p.name, p.display.width, p.display.height,
                    p.display.shape == hal::DisplayShape::Round ? "round" : "rect", p.description);
}

namespace {
bool parseSize(const std::string& s, uint16_t& w, uint16_t& h) {
    unsigned a = 0, b = 0;
    char x = 0;
    std::istringstream in(s);
    if (!(in >> a >> x >> b) || (x != 'x' && x != 'X') || a < 16 || b < 16 || a > 2048 || b > 2048) return false;
    w = static_cast<uint16_t>(a);
    h = static_cast<uint16_t>(b);
    return true;
}

bool parseShape(const std::string& s, hal::DisplayShape& shape) {
    if (s == "round" || s == "circle") shape = hal::DisplayShape::Round;
    else if (s == "rect" || s == "rectangle" || s == "square") shape = hal::DisplayShape::Rectangle;
    else return false;
    return true;
}
}  // namespace

std::optional<Options> parseOptions(int argc, char** argv, int& exitCode) {
    Options o;
    bool micSet = false;
    bool displaySet = false;
    bool llmSet = false;
    exitCode = 0;
    auto fail = [&](const std::string& msg) -> std::optional<Options> {
        std::fprintf(stderr, "toy-sim: %s (try --help)\n", msg.c_str());
        exitCode = 2;
        return std::nullopt;
    };
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](std::string& v) {
            if (i + 1 >= argc) return false;
            v = argv[++i];
            return true;
        };
        std::string v;
        if (a == "-h" || a == "--help") {
            printUsage(argv[0]);
            return std::nullopt;
        } else if (a == "--headless") {
            o.headless = true;
        } else if (a == "--classic-window") {
            o.classicWindow = true;
        } else if (a == "--no-open") {
            o.openPage = false;
        } else if (a == "--no-sound") {
            o.muteAudioOut = true;
        } else if (a == "--status") {
            o.printStatus = true;
        } else if (a == "--device") {
            o.device = true;
        } else if (a == "--no-device") {
            o.noDevice = true;
        } else if (a == "--seed" && i + 1 < argc) {
            const long n = std::atol(argv[++i]);
            if (n < 1) return fail("--seed takes a number from 1");
            o.seed = static_cast<uint32_t>(n);
        } else if (a == "--now" && i + 1 < argc) {
            o.now = argv[++i];
            if (brain::dayPart(o.now) == brain::DayPart::Unknown) return fail("--now takes a time like 2026-12-23T08:10");
        } else if (a == "--scenarios" && i + 1 < argc) {
            o.scenarios = argv[++i];
            o.headless = true;
        } else if (a == "--scenario-llm" && i + 1 < argc) {
            o.scenarioLlm = argv[++i];
        } else if (a == "--scenario-file" && i + 1 < argc) {
            o.scenarioFile = argv[++i];
        } else if (a == "--scenario-out" && i + 1 < argc) {
            o.scenarioOut = argv[++i];
        } else if (a == "--scenario-repeat" && i + 1 < argc) {
            o.scenarioRepeat = std::atoi(argv[++i]);
            if (o.scenarioRepeat < 1 || o.scenarioRepeat > 10) return fail("--scenario-repeat takes 1 to 10");
        } else if (a == "--scenario-every-turn") {
            o.scenarioEveryTurn = true;
        } else if (a == "--list-models") {
            o.listModels = true;
        } else if (a == "--scenario-patient") {
            o.scenarioPatient = true;
        } else if (a == "--scenario-off" && i + 1 < argc) {
            o.scenarioOff = argv[++i];
            if (o.scenarioOff != "mark" && o.scenarioOff != "written" && o.scenarioOff != "ask") return fail("--scenario-off takes mark, written or ask");
        } else if (a == "--calm") {
            o.calm = true;
        } else if (a == "--hands-free" && i + 1 < argc) {
            const std::string v = argv[++i];
            if (v != "on" && v != "off") return fail("--hands-free takes on or off");
            o.handsFree = v == "on";
            o.handsFreeSet = true;
        } else if (a == "--duplex" && i + 1 < argc) {
            const std::string v = argv[++i];
            if (v != "on" && v != "off") return fail("--duplex takes on or off");
            o.duplex = v == "on";
            o.duplexSet = true;
        } else if (a == "--echo" && i + 1 < argc) {
            o.echoDb = static_cast<float>(std::atof(argv[++i]));
        } else if (a == "--no-discovery") {
            o.deviceDiscovery = false;
        } else if (a == "--keep-display") {
            o.deviceFollowDisplay = false;
        } else if (a == "--laptop-speaker") {
            o.device = true;
            o.deviceLaptopSpeaker = true;
        } else if (a == "--no-link-sim") {
            o.linkSim = false;
        } else if (a == "--link-latency" || a == "--link-jitter" || a == "--link-stalls") {
            if (!next(v)) return fail(a + " needs a value");
            const long n = std::atol(v.c_str());
            if (n < 0 || n > 2000) return fail(a + " must be 0..2000");
            if (a == "--link-latency") o.linkLatencyMs = static_cast<uint32_t>(n);
            else if (a == "--link-jitter") o.linkJitterMs = static_cast<uint32_t>(n);
            else o.linkStallsPerMin = static_cast<uint32_t>(n);
        } else if (a == "--device-port" || a == "--device-token" || a == "--device-name" || a == "--device-style") {
            if (!next(v)) return fail(a + " needs a value");
            o.device = true;
            if (a == "--device-port") {
                const long p = std::atol(v.c_str());
                if (p < 0 || p > 65535) return fail("--device-port must be 0..65535");
                o.devicePort = static_cast<uint16_t>(p);
            } else if (a == "--device-token") {
                o.deviceToken = v;
            } else if (a == "--device-name") {
                o.deviceName = v;
            } else {
                o.deviceStyle = v;
            }
        } else if (a == "--forget") {
            o.forgetProfile = true;
        } else if (a == "--show-memory") {
            o.showMemory = true;
        } else if (a == "--export-marks") {
            o.exportMarks = true;
        } else if (a == "--list-voices") {
            o.listVoices = true;
        } else if (!next(v)) {
            return fail("missing value or unknown option " + a);
        } else if (a == "--export-state") {
            o.exportState = v;
        } else if (a == "--import-state") {
            o.importState = v;
        } else if (a == "--import-dates") {
            if (v != "keep" && v != "now") return fail("--import-dates must be keep or now");
            o.importAsIfNow = v == "now";
        } else if (a == "--band") {
            brain::AgeBand b;
            if (v != "auto" && !brain::parseAgeBand(v, b)) return fail("unknown band " + v + " (2, 3-4, 5-6, 7-8, 9-10, auto)");
            o.band = v;
        } else if (a == "--preset") {
            auto it = std::find_if(presets().begin(), presets().end(), [&](const Preset& p) { return v == p.name; });
            if (it == presets().end()) return fail("unknown preset " + v);
            o.display = it->display;
            displaySet = true;
        } else if (a == "--ui-port") {
            const long p = std::atol(v.c_str());
            if (p < 0 || p > 65535) return fail("--ui-port must be 0..65535");
            o.uiPort = static_cast<uint16_t>(p);
        } else if (a == "--width") {
            int n = std::atoi(v.c_str());
            if (n < 16 || n > 2048) return fail("bad width");
            o.display.width = static_cast<uint16_t>(n);
            displaySet = true;
        } else if (a == "--height") {
            int n = std::atoi(v.c_str());
            if (n < 16 || n > 2048) return fail("bad height");
            o.display.height = static_cast<uint16_t>(n);
            displaySet = true;
        } else if (a == "--size") {
            if (!parseSize(v, o.display.width, o.display.height)) return fail("bad size " + v);
            displaySet = true;
        } else if (a == "--shape") {
            if (!parseShape(v, o.display.shape)) return fail("bad shape " + v);
        } else if (a == "--scale") {
            o.scale = std::clamp(std::atoi(v.c_str()), 1, 8);
        } else if (a == "--mic") {
            micSet = true;
            if (v == "device") o.mic = MicMode::Device;
            else if (v == "tone") o.mic = MicMode::Tone;
            else if (v == "silence") o.mic = MicMode::Silence;
            else return fail("bad mic mode " + v);
        } else if (a == "--mic-wav") {
            micSet = true;
            o.mic = MicMode::Wav;
            o.micWav = v;
        } else if (a == "--tone") {
            o.toneHz = static_cast<float>(std::atof(v.c_str()));
        } else if (a == "--speaker-wav") {
            o.speakerWav = v;
        } else if (a == "--volume") {
            const long n = std::atol(v.c_str());
            if (n < 0 || n > 100) return fail("--volume must be 0..100");
            o.volumePercent = static_cast<uint8_t>(n);
        } else if (a == "--rate") {
            int r = std::atoi(v.c_str());
            if (r < 8000 || r > 48000) return fail("bad rate");
            o.sampleRate = static_cast<uint32_t>(r);
        } else if (a == "--script") {
            o.script = v;
        } else if (a == "--duration") {
            o.durationMs = static_cast<uint64_t>(std::atoll(v.c_str()));
        } else if (a == "--screenshot") {
            o.screenshot = v;
        } else if (a == "--storage") {
            o.storageDir = v;
        } else if (a == "--camera-jpeg") {
            o.cameraJpeg = v;
        } else if (a == "--brain") {
            o.brain = v;
            if (o.brain != "intro" && o.brain != "parrot") return fail("--brain must be intro or parrot");
        } else if (a == "--lang") {
            o.lang = v;
            if (o.lang != "ru" && o.lang != "en") return fail("--lang must be ru or en");
        } else if (a == "--stt") {
            o.stt = v;
            if (o.stt != "auto" && o.stt != "sherpa" && o.stt != "tinyasr" && o.stt != "typed")
                return fail("--stt must be auto, sherpa, tinyasr or typed");
        } else if (a == "--stt-dir") {
            o.sttDir = v;
        } else if (a == "--llm") {
            o.llm = v;
            llmSet = true;
            if (o.llm != "auto" && o.llm != "off") return fail("--llm must be auto or off");
        } else if (a == "--llm-order") {
            o.llmOrder = v;
        } else if (a == "--llm-local") {
            o.llmLocal = v;
            if (v != "auto" && v != "off" && v.rfind("http://", 0) != 0 && v.rfind("https://", 0) != 0)
                return fail("--llm-local must be auto, off or an http:// address");
        } else if (a == "--secrets") {
            o.secrets = v;
        } else if (a == "--cloud-marks") {
            if (v != "on" && v != "off" && v != "auto") return fail("--cloud-marks must be on, off or auto");
            o.cloudMarks = v;
        } else if (a == "--perf-log") {
            if (v != "on" && v != "off" && v != "auto") return fail("--perf-log must be on, off or auto");
            o.perfLog = v;
        } else if (a == "--cloud-secrets") {
            o.cloudSecrets = v;
        } else if (a == "--cloud-db") {
            o.cloudDb = v;
        } else if (a == "--voice") {
            o.voice = v;  // ids are checked once the voices are known
        } else if (a == "--tts-dir") {
            o.ttsDir = v;
        } else if (a == "--face") {
            core::FaceStyle fs;
            if (!core::parseFaceStyle(v, fs)) return fail("--face must be plush, classic or eye");
            o.face = v;
        } else if (a == "--face-gallery") {
            o.faceGallery = v;
        } else if (a == "--say") {
            o.say = v;
        } else if (a == "--sing") {
            o.sing = v;
        } else if (a == "--singer") {
            if (v != "auto" && v != "voice") return fail("--singer must be auto or voice");
            o.singer = v;
            o.singerSet = true;
        } else if (a == "--sing-dir") {
            o.singDir = v;
        } else if (a == "--sing-gender") {
            char* end = nullptr;
            const float g = std::strtof(v.c_str(), &end);
            if (end == v.c_str() || *end || g < -1.0f || g > 1.0f) return fail("--sing-gender must be from -1 to 1");
            o.singGender = g;
        } else if (a == "--pitch") {
            char* end = nullptr;
            const long p = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || *end || p < -4 || p > 12) return fail("--pitch must be a whole number from -4 to 12");
            o.pitch = static_cast<int>(p);
            o.pitchSet = true;
        } else {
            return fail("unknown option " + a);
        }
    }
    if (o.headless && o.voice == "auto" && o.say.empty() && o.sing.empty()) o.voice = "babble";
    // Headless runs (tests, CI) stay repeatable and quick: no singer unless asked.
    if (o.headless && !o.singerSet && o.sing.empty()) o.singer = "voice";
    if (o.headless && o.stt == "auto") o.stt = "typed";
    if (!o.headless && !o.classicWindow && !displaySet) o.display.width = o.display.height = 480;
    if (o.headless && !llmSet) o.llm = "off";
    if (o.headless && !micSet) o.mic = MicMode::Tone;
    if (o.headless && !o.duplexSet) o.duplex = false;
    if (o.headless && !o.handsFreeSet) o.handsFree = o.duplex;
    if (o.headless && o.mic == MicMode::Device) return fail("--mic device needs a window; use tone, silence or --mic-wav");
    return o;
}

// ----------------------------------------------------------------- script
bool Script::load(const std::string& path, std::string& error) {
    std::ifstream f(path);
    if (!f) {
        error = "cannot open script " + path;
        return false;
    }
    std::string line;
    int lineNo = 0;
    while (std::getline(f, line)) {
        ++lineNo;
        if (auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        std::istringstream in(line);
        ScriptEvent ev;
        std::string when;
        if (!(in >> when)) continue;
        {
            std::string num = when;
            if (when.rfind("idle+", 0) == 0) {
                ev.when = When::WhenIdle;
                num = when.substr(5);
            } else if (when.rfind("speaking+", 0) == 0) {
                ev.when = When::WhenSpeaking;
                num = when.substr(9);
            } else if (when.rfind("listening+", 0) == 0) {
                ev.when = When::WhenListening;
                num = when.substr(10);
            } else if (when[0] == '+') {
                ev.when = When::AfterPrevious;
                num = when.substr(1);
            }
            char* end = nullptr;
            ev.atMs = std::strtoull(num.c_str(), &end, 10);
            if (num.empty() || *end != 0) {
                error = path + ":" + std::to_string(lineNo) + ": expected '<ms>|+<ms>|idle+<ms>|speaking+<ms>|listening+<ms> <command> [arg]'";
                return false;
            }
        }
        if (!(in >> ev.command)) {
            error = path + ":" + std::to_string(lineNo) + ": missing command";
            return false;
        }
        if (ev.command == "mark" || ev.command == "mark_line") {
            // mark <reason>[|note[|better line]]: a grown-up marks the toy's last line.
            // mark_line <n> <reason>[|…]: the line n before the last (1 = the one before).
            std::getline(in >> std::ws, ev.arg);
            while (!ev.arg.empty() && (ev.arg.back() == ' ' || ev.arg.back() == '\t' || ev.arg.back() == '\r'))
                ev.arg.pop_back();
            events_.push_back(ev);
            continue;
        }
        if (ev.command == "text") {
            // text <words…>: the goggle eye shows these words (rest of the line).
            std::getline(in >> std::ws, ev.arg);
            while (!ev.arg.empty() && (ev.arg.back() == ' ' || ev.arg.back() == '\t' || ev.arg.back() == '\r'))
                ev.arg.pop_back();
            events_.push_back(ev);
            continue;
        }
        if (ev.command == "child") {
            // child <words…>: the rest of the line is what the child says.
            std::getline(in >> std::ws, ev.arg);
            while (!ev.arg.empty() && (ev.arg.back() == ' ' || ev.arg.back() == '\t' || ev.arg.back() == '\r'))
                ev.arg.pop_back();
            events_.push_back({ev.atMs, "child_says", ev.arg, ev.when});
            if (ev.when == When::At) {
                events_.push_back({ev.atMs, "squeeze_down", ""});
                events_.push_back({ev.atMs + childHoldMs(ev.arg), "squeeze_up", ""});
            } else {
                events_.push_back({0, "squeeze_down", "", When::AfterPrevious});
                events_.push_back({childHoldMs(ev.arg), "squeeze_up", "", When::AfterPrevious});
            }
            continue;
        }
        if (ev.command == "over") {
            std::string ms, spoken;
            in >> ms;
            std::getline(in >> std::ws, spoken);
            while (!spoken.empty() && (spoken.back() == ' ' || spoken.back() == '\t' || spoken.back() == '\r')) spoken.pop_back();
            events_.push_back({ev.atMs, "child_says", spoken, ev.when});
            events_.push_back({ev.when == When::At ? ev.atMs : 0, "voice", ms, ev.when == When::At ? When::At : When::AfterPrevious});
            continue;
        }
        in >> ev.arg;
        if (ev.command == "squeeze") {
            // Shorthand: squeeze <hold_ms> expands to down + up.
            uint64_t hold = ev.arg.empty() ? 1000 : std::strtoull(ev.arg.c_str(), nullptr, 10);
            events_.push_back({ev.atMs, "squeeze_down", "", ev.when});
            if (ev.when == When::At) events_.push_back({ev.atMs + hold, "squeeze_up", ""});
            else events_.push_back({hold, "squeeze_up", "", When::AfterPrevious});
            continue;
        }
        events_.push_back(ev);
    }
    const bool allAbsolute =
        std::all_of(events_.begin(), events_.end(), [](const ScriptEvent& e) { return e.when == When::At; });
    if (allAbsolute)
        std::stable_sort(events_.begin(), events_.end(),
                         [](const ScriptEvent& a, const ScriptEvent& b) { return a.atMs < b.atMs; });
    return true;
}

uint64_t Script::lastMs() const {
    uint64_t last = 0;
    for (const auto& e : events_) {
        if (e.when != When::At) return 0;
        last = std::max(last, e.atMs);
    }
    return last;
}

std::vector<ScriptEvent> Script::due(uint64_t nowMs, bool toyIdle, bool speaking, bool listening) {
    std::vector<ScriptEvent> out;
    while (next_ < events_.size()) {
        const ScriptEvent& e = events_[next_];
        bool fire = false;
        switch (e.when) {
            case When::At: fire = e.atMs <= nowMs; break;
            case When::AfterPrevious: fire = lastFiredMs_ + e.atMs <= nowMs; break;
            case When::WhenIdle:
            case When::WhenSpeaking:
            case When::WhenListening:
                if (!(e.when == When::WhenIdle ? toyIdle : e.when == When::WhenSpeaking ? speaking : listening)) {
                    idleArmed_ = false;
                    leftState_ = true;
                } else if (e.when != When::WhenIdle && !leftState_) {
                    break;
                } else if (!idleArmed_) {
                    idleArmed_ = true;
                    idleSinceMs_ = nowMs;
                }
                fire = idleArmed_ && idleSinceMs_ + e.atMs <= nowMs;
                break;
        }
        if (!fire) break;
        idleArmed_ = false;
        leftState_ = false;
        lastFiredMs_ = nowMs;
        out.push_back(events_[next_++]);
        if (out.back().when != When::At && out.back().when != When::AfterPrevious) break;  // let the toy react first
    }
    return out;
}

bool applyCommand(SimBoard& sim, const std::string& c, const std::string& arg, std::string& error) {
    using K = hal::InputKind;
    auto& p = sim.power.state();
    if (c == "squeeze_down") sim.press(K::SqueezeDown);
    else if (c == "squeeze_up") sim.press(K::SqueezeUp);
    else if (c == "stop") sim.press(K::StopPressed);
    else if (c == "mute_on") sim.press(K::MuteOn);
    else if (c == "mute_off") sim.press(K::MuteOff);
    else if (c == "shutter_close") sim.press(K::ShutterClosed);
    else if (c == "shutter_open") sim.press(K::ShutterOpen);
    else if (c == "tap") sim.press(K::Tap);
    else if (c == "long_press") sim.press(K::LongPress);
    else if (c == "shake") sim.press(K::Shake);
    else if (c == "pickup") sim.press(K::PickedUp);
    else if (c == "battery") p.batteryPercent = static_cast<uint8_t>(std::clamp(std::atoi(arg.c_str()), 0, 100));
    else if (c == "temp") p.temperatureC = static_cast<float>(std::atof(arg.c_str()));
    else if (c == "charging") p.charging = arg == "1" || arg == "on" || arg == "true";
    else if (c == "child_says") sim.childSays.push_back(arg);
    else if (c == "shape") {
        auto info = sim.eyes.info();
        if (!parseShape(arg, info.shape)) {
            error = "bad shape " + arg;
            return true;
        }
        sim.eyes.setInfo(info);
    } else if (c == "resize") {
        auto info = sim.eyes.info();
        if (!parseSize(arg, info.width, info.height)) {
            error = "bad size " + arg;
            return true;
        }
        sim.eyes.setInfo(info);
    } else if (c == "screenshot") {
        if (!writePng(arg, sim.eyes.frame(), sim.eyes.frameWidth(), sim.eyes.frameHeight(), sim.eyes.info().shape,
                      sim.eyes.brightness()))
            error = "cannot write " + arg;
    } else if (c == "quit") {
        return false;
    } else {
        error = "unknown command " + c;
    }
    return true;
}

uint64_t childHoldMs(const std::string& text) {
    // Roughly speaking time: 0.5 s plus 50 ms a byte, at most 4 s.
    return std::min<uint64_t>(4000, 500 + 50 * text.size() / 2);
}

// ------------------------------------------------------------------ audio
namespace {
uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
void put32(std::ostream& o, uint32_t v) {
    char b[4] = {char(v), char(v >> 8), char(v >> 16), char(v >> 24)};
    o.write(b, 4);
}
void put16(std::ostream& o, uint16_t v) {
    char b[2] = {char(v), char(v >> 8)};
    o.write(b, 2);
}
}  // namespace

bool readWav(const std::string& path, uint32_t wantRate, std::vector<int16_t>& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot open " + path;
        return false;
    }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) {
        error = path + " is not a WAV file";
        return false;
    }
    uint16_t fmt = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    size_t pos = 12;
    const uint8_t* pcm = nullptr;
    size_t pcmLen = 0;
    while (pos + 8 <= d.size()) {
        uint32_t len = le32(&d[pos + 4]);
        const uint8_t* body = &d[pos + 8];
        size_t avail = std::min<size_t>(len, d.size() - pos - 8);
        if (!std::memcmp(&d[pos], "fmt ", 4) && avail >= 16) {
            fmt = le16(body);
            channels = le16(body + 2);
            rate = le32(body + 4);
            bits = le16(body + 14);
        } else if (!std::memcmp(&d[pos], "data", 4)) {
            pcm = body;
            pcmLen = avail;
        }
        pos += 8 + len + (len & 1);
    }
    // 16-bit PCM, or 32-bit float (what Python's soundfile writes).
    const bool isFloat = fmt == 3 && bits == 32;
    if (!((fmt == 1 && bits == 16) || isFloat) || channels == 0 || !pcm) {
        error = path + ": only 16-bit PCM or 32-bit float WAV is supported";
        return false;
    }
    const size_t bytes = isFloat ? 4u : 2u;
    const size_t frames = pcmLen / (bytes * channels);
    std::vector<int16_t> mono(frames);
    for (size_t i = 0; i < frames; ++i) {
        int32_t sum = 0;
        for (uint16_t c = 0; c < channels; ++c) {
            const uint8_t* at = pcm + bytes * (i * channels + c);
            if (isFloat) {
                const uint32_t bitsLe = le32(at);
                float f;
                std::memcpy(&f, &bitsLe, sizeof f);
                sum += static_cast<int32_t>(std::lround(std::clamp(f, -1.0f, 1.0f) * 32767.0f));
            } else {
                sum += static_cast<int16_t>(le16(at));
            }
        }
        mono[i] = static_cast<int16_t>(sum / channels);
    }
    if (rate == wantRate || rate == 0) {
        out = std::move(mono);
        return true;
    }
    // Linear resample to the toy's rate.
    const size_t n = static_cast<size_t>(static_cast<double>(frames) * wantRate / rate);
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        double src = static_cast<double>(i) * rate / wantRate;
        size_t a = static_cast<size_t>(src);
        size_t b = std::min(a + 1, frames - 1);
        double t = src - a;
        out[i] = static_cast<int16_t>(mono[a] * (1 - t) + mono[b] * t);
    }
    return true;
}

bool WavWriter::open(const std::string& path, uint32_t rate) {
    rate_ = rate;
    f_.open(path, std::ios::binary | std::ios::trunc);
    if (!f_) return false;
    f_.write("RIFF\0\0\0\0WAVEfmt ", 16);
    put32(f_, 16);
    put16(f_, 1);
    put16(f_, 1);
    put32(f_, rate);
    put32(f_, rate * 2);
    put16(f_, 2);
    put16(f_, 16);
    f_.write("data\0\0\0\0", 8);
    return true;
}

void WavWriter::write(const int16_t* s, size_t n) {
    if (!f_.is_open()) return;
    for (size_t i = 0; i < n; ++i) put16(f_, static_cast<uint16_t>(s[i]));
    samples_ += n;
}

void WavWriter::close() {
    if (!f_.is_open()) return;
    const uint32_t bytes = static_cast<uint32_t>(samples_ * 2);
    f_.seekp(4);
    put32(f_, 36 + bytes);
    f_.seekp(40);
    put32(f_, bytes);
    f_.close();
}

MicSource::MicSource(MicMode mode, uint32_t rate, float toneHz, std::vector<int16_t> wav)
    : mode_(mode), rate_(rate), toneHz_(toneHz), wav_(std::move(wav)) {}

void MicSource::setEcho(float db) {
    echo_ = db > -90.0f ? std::pow(10.0f, db / 20.0f) : 0.0f;
    room_.assign(rate_, 0.0f);
    roomRead_ = roomWrite_ = 0;
}

void MicSource::played(const int16_t* samples, size_t n) {
    if (echo_ <= 0.0f || room_.empty()) return;
    // The direct sound and a few reflections.
    static constexpr struct { uint32_t ms; float gain; } kPaths[] = {{80, 1.0f}, {84, -0.5f}, {91, 0.4f}, {103, -0.25f}, {121, 0.15f}};
    for (size_t i = 0; i < n; ++i, ++roomWrite_)
        for (const auto& p : kPaths)
            room_[(roomWrite_ + p.ms * rate_ / 1000) % room_.size()] += p.gain * echo_ * static_cast<float>(samples[i]);
}

void MicSource::say(std::vector<int16_t> voice) {
    voice_ = std::move(voice);
    voicePos_ = 0;
}

// A voice without words: syllables of a gliding pitch with harmonics.
std::vector<int16_t> MicSource::syllables(uint32_t ms, uint32_t rate) {
    std::vector<int16_t> out(static_cast<size_t>(ms) * rate / 1000);
    double phase = 0.0;
    const double syllable = 0.22 * rate;
    for (size_t i = 0; i < out.size(); ++i) {
        const double at = std::fmod(static_cast<double>(i), syllable) / syllable;
        const double hz = 300.0 * (1.0 + 0.25 * at);
        phase += 2.0 * 3.14159265358979 * hz / rate;
        const double loud = 5000.0 * std::min(1.0, 6.0 * std::min(at, 1.0 - at) + 0.1);
        out[i] = static_cast<int16_t>(loud * (0.6 * std::sin(phase) + 0.3 * std::sin(2 * phase) + 0.2 * std::sin(5 * phase)));
    }
    return out;
}

void MicSource::pump(SimMic& mic, uint64_t nowMs) {
    const uint64_t elapsed = nowMs - lastMs_;
    lastMs_ = nowMs;
    // The room goes on whether or not the microphone listens.
    std::vector<float> room(static_cast<size_t>(elapsed * rate_ / 1000), 0.0f);
    for (float& v : room) {
        if (voicePos_ < voice_.size()) v += static_cast<float>(voice_[voicePos_++]);
        if (echo_ > 0.0f) {
            float& e = room_[roomRead_++ % room_.size()];
            v += e;
            e = 0.0f;
        }
    }
    // Sound stops being played while time goes on: keep the two in step.
    if (roomWrite_ < roomRead_) roomWrite_ = roomRead_;
    if (!mic.started()) return;
    if (mic.startCount() != lastStart_) {
        // New capture: the WAV plays from its start, like a child starting to talk.
        lastStart_ = mic.startCount();
        wavPos_ = 0;
        carry_ = 0;
        return;
    }
    carry_ += static_cast<double>(elapsed) * rate_ / 1000.0;
    const size_t n = static_cast<size_t>(carry_);
    carry_ -= static_cast<double>(n);
    if (n == 0) return;
    std::vector<int16_t> buf(n, 0);
    if (mode_ == MicMode::Tone) {
        // A warbling tone so playback is easy to tell from the input.
        for (size_t i = 0; i < n; ++i) {
            const double f = toneHz_ * (1.0 + 0.15 * std::sin(phase_ * 0.0007));
            phase_ += 2.0 * 3.14159265358979 * f / rate_;
            buf[i] = static_cast<int16_t>(9000.0 * std::sin(phase_));
        }
    } else if (mode_ == MicMode::Wav) {
        for (size_t i = 0; i < n && wavPos_ < wav_.size(); ++i) buf[i] = wav_[wavPos_++];
    }
    for (size_t i = 0; i < std::min(n, room.size()); ++i)
        buf[i] = static_cast<int16_t>(std::clamp(static_cast<float>(buf[i]) + room[i], -32768.0f, 32767.0f));
    mic.feed(buf.data(), buf.size());
}

// ------------------------------------------------------------ screenshots
bool insidePanel(int x, int y, int w, int h, hal::DisplayShape shape) {
    if (shape == hal::DisplayShape::Rectangle) return true;
    const double r = std::min(w, h) / 2.0;
    const double dx = x + 0.5 - w / 2.0;
    const double dy = y + 0.5 - h / 2.0;
    return dx * dx + dy * dy <= r * r;
}

namespace {
uint32_t crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
    static std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(uint8_t(x >> 24));
    v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));
    v.push_back(uint8_t(x));
}

void chunk(std::ofstream& f, const char* type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> buf;
    be32(buf, static_cast<uint32_t>(data.size()));
    buf.insert(buf.end(), type, type + 4);
    buf.insert(buf.end(), data.begin(), data.end());
    be32(buf, crc32(buf.data() + 4, buf.size() - 4));
    f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
}
}  // namespace

bool writePng(const std::string& path, const std::vector<uint16_t>& px, int w, int h, hal::DisplayShape shape,
              uint8_t brightness) {
    if (w <= 0 || h <= 0 || px.size() != static_cast<size_t>(w) * h) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write("\x89PNG\r\n\x1a\n", 8);
    std::vector<uint8_t> ihdr;
    be32(ihdr, static_cast<uint32_t>(w));
    be32(ihdr, static_cast<uint32_t>(h));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
    chunk(f, "IHDR", ihdr);

    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(h) * (1 + 3 * w));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x) {
            if (!insidePanel(x, y, w, h, shape)) {
                raw.insert(raw.end(), {40, 40, 44});
                continue;
            }
            const uint16_t p = px[static_cast<size_t>(y) * w + x];
            const int r = ((p >> 11) & 0x1F) * 255 / 31, g = ((p >> 5) & 0x3F) * 255 / 63, b = (p & 0x1F) * 255 / 31;
            raw.push_back(uint8_t(r * brightness / 100));
            raw.push_back(uint8_t(g * brightness / 100));
            raw.push_back(uint8_t(b * brightness / 100));
        }
    }
    // zlib stream with stored (uncompressed) deflate blocks.
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    do {
        const size_t n = std::min<size_t>(65535, raw.size() - pos);
        const bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos), raw.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    be32(z, (b << 16) | a);
    chunk(f, "IDAT", z);
    chunk(f, "IEND", {});
    return static_cast<bool>(f);
}

}  // namespace toy::sim

namespace toy::sim {

namespace {
// The goggle eye in every mood, expression and panel.
bool writeEyeGallery(const std::string& path, const hal::DisplayInfo& tile, double* msPerFrame) {
    struct Entry {
        std::string label;
        core::EyePose pose;
    };
    std::vector<Entry> entries;
    for (int i = 0; i < core::kMoodCount; ++i) {
        core::EyePose p;
        p.mood = static_cast<core::Mood>(i);
        p.nowMs = 1900;  // the sad eye's tear is on its way
        p.moodLevel = 1.0f;
        entries.push_back({core::toString(p.mood), p});
    }
    auto expr = [&](const char* label, core::Expression e, float level = 0.0f, float hear = 0.0f) {
        core::EyePose p;
        p.expression = e;
        p.level = level;
        p.hearLevel = hear;
        entries.push_back({label, p});
    };
    expr("listening", core::Expression::Listening);
    expr("hears a voice", core::Expression::Listening, 0.0f, 0.9f);
    expr("talking (loud)", core::Expression::Talking, 0.9f);
    expr("thinking", core::Expression::Thinking);
    expr("mic muted", core::Expression::Muted);
    expr("too hot", core::Expression::Hot);
    {
        core::EyePose p;
        p.blink = 0.6f;
        entries.push_back({"blinking", p});
    }
    {
        core::EyePose p;
        p.lookX = -0.8f;
        p.lookY = 0.3f;
        entries.push_back({"looks left", p});
    }
    {
        core::EyePose p;
        p.customIris = true;
        p.iris = core::rgb565(60, 120, 200);  // a favourite blue
        p.mood = core::Mood::Happy;
        p.moodLevel = 1.0f;
        entries.push_back({"favourite blue", p});
    }
    {
        core::EyePose p;
        p.shiftY = -0.12f;
        entries.push_back({"room for a caption", p});
    }
    {
        core::EyePose p;
        p.panel = core::FacePanel::Info;
        p.panelTitle = "status";
        p.panelLines = {"battery 82%", "31\u00B0C  idle", "up 12:05  turns 3", "wifi home -54 dBm", "link laptop ok"};
        p.panelGauge = 0.82f;
        entries.push_back({"info panel", p});
    }
    {
        core::EyePose p;
        p.panel = core::FacePanel::Text;
        p.panelLines = {"Привет! Hello!"};
        entries.push_back({"text panel", p});
    }

    const int cols = 6;
    const int labelH = 22, gap = 8;
    const int cellW = tile.width + gap, cellH = tile.height + labelH + gap;
    const int rows = static_cast<int>((entries.size() + cols - 1) / cols);
    const int W = cols * cellW + gap, H = rows * cellH + gap;
    std::vector<uint16_t> sheet(static_cast<size_t>(W) * H, core::rgb565(40, 40, 44));
    std::vector<uint16_t> fb;
    if (msPerFrame) {
        core::GoggleEyeRenderer r;
        core::EyePose p = entries[2].pose;  // excited: stars
        const int n = 60;
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < n; ++k) {
            p.nowMs = static_cast<uint64_t>(k) * 33;
            r.draw(fb, tile, p);
        }
        *msPerFrame = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n;
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        const int x0 = gap + static_cast<int>(i % cols) * cellW, y0 = gap + static_cast<int>(i / cols) * cellH;
        core::GoggleEyeRenderer r;
        r.setSmoothing(false);
        r.draw(fb, tile, entries[i].pose);
        for (int y = 0; y < tile.height; ++y)
            for (int x = 0; x < tile.width; ++x)
                if (insidePanel(x, y, tile.width, tile.height, tile.shape))
                    sheet[static_cast<size_t>(y0 + y) * W + x0 + x] = fb[static_cast<size_t>(y) * tile.width + x];
        const int tw = core::textWidth(core::FontSize::Small, entries[i].label);
        core::drawText(sheet, W, H, x0 + (tile.width - tw) / 2, y0 + tile.height + 3, core::FontSize::Small,
                       entries[i].label, core::rgb565(230, 230, 235));
    }
    return writePng(path, sheet, W, H, hal::DisplayShape::Rectangle, 100);
}
}  // namespace

bool writeFaceGallery(const std::string& path, const hal::DisplayInfo& tile, double* msPerFrame, bool eye) {
    if (eye) return writeEyeGallery(path, tile, msPerFrame);
    struct Entry {
        const char* label;
        core::EyePose pose;
        bool classic = false;
    };
    std::vector<Entry> entries;
    auto mood = [&](core::Mood m) {
        core::EyePose p;
        p.mood = m;
        p.moodLevel = 1.0f;
        entries.push_back({core::toString(m), p});
    };
    for (int i = 0; i < core::kMoodCount; ++i) mood(static_cast<core::Mood>(i));
    auto expr = [&](const char* label, core::Expression e) {
        core::EyePose p;
        p.expression = e;
        entries.push_back({label, p});
    };
    expr("listening", core::Expression::Listening);
    expr("thinking", core::Expression::Thinking);
    expr("mic muted", core::Expression::Muted);
    expr("too hot", core::Expression::Hot);
    // Mouth shapes while talking, from the voice: loud and open, round, wide, a hiss.
    auto talk = [&](const char* label, float open, float wide, float teeth, core::Mood m) {
        core::EyePose p;
        p.expression = core::Expression::Talking;
        p.level = open;
        p.mouthOpen = open;
        p.mouthWide = wide;
        p.mouthTeeth = teeth;
        p.mood = m;
        p.moodLevel = 1.0f;
        entries.push_back({label, p});
    };
    talk("talk \"a\"", 0.85f, 0.6f, 0.0f, core::Mood::Happy);
    talk("talk \"o\"", 0.6f, 0.05f, 0.0f, core::Mood::Neutral);
    talk("talk \"i\"", 0.35f, 1.0f, 0.0f, core::Mood::Neutral);
    talk("talk \"s\"", 0.2f, 0.9f, 1.0f, core::Mood::Neutral);
    talk("talk, sad", 0.5f, 0.4f, 0.0f, core::Mood::Sad);
    {
        core::EyePose p;
        p.blink = 1.0f;
        entries.push_back({"blink", p});
    }
    {
        core::EyePose p;
        p.customSkin = true;
        p.skinRgb = 0xF59AC8;  // a pastel of a favourite pink
        p.mood = core::Mood::Happy;
        p.moodLevel = 1.0f;
        entries.push_back({"favourite pink", p});
    }
    {
        core::EyePose p;
        entries.push_back({"classic face", p, true});
    }

    const int cols = 6;
    const int labelH = 22, gap = 8;
    const int cellW = tile.width + gap, cellH = tile.height + labelH + gap;
    const int rows = static_cast<int>((entries.size() + cols - 1) / cols);
    const int W = cols * cellW + gap, H = rows * cellH + gap;
    std::vector<uint16_t> sheet(static_cast<size_t>(W) * H, core::rgb565(40, 40, 44));
    std::vector<uint16_t> fb;
    if (msPerFrame) {
        // Time the plush face on a busy pose (talking, excited) over a few frames.
        core::PlushFaceRenderer r;
        core::EyePose p = entries[2].pose;
        const int n = 60;
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < n; ++k) {
            p.nowMs = static_cast<uint64_t>(k) * 33;
            r.draw(fb, tile, p);
        }
        *msPerFrame = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n;
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        const int x0 = gap + static_cast<int>(i % cols) * cellW, y0 = gap + static_cast<int>(i / cols) * cellH;
        if (entries[i].classic) {
            core::EyesRenderer r;
            r.render(fb, tile, entries[i].pose);
        } else {
            core::PlushFaceRenderer r;
            r.setSmoothing(false);
            r.draw(fb, tile, entries[i].pose);
        }
        for (int y = 0; y < tile.height; ++y)
            for (int x = 0; x < tile.width; ++x)
                if (insidePanel(x, y, tile.width, tile.height, tile.shape))
                    sheet[static_cast<size_t>(y0 + y) * W + x0 + x] = fb[static_cast<size_t>(y) * tile.width + x];
        const int tw = core::textWidth(core::FontSize::Small, entries[i].label);
        core::drawText(sheet, W, H, x0 + (tile.width - tw) / 2, y0 + tile.height + 3, core::FontSize::Small,
                       entries[i].label, core::rgb565(230, 230, 235));
    }
    return writePng(path, sheet, W, H, hal::DisplayShape::Rectangle, 100);
}

}  // namespace toy::sim
