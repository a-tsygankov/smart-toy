# tiny-voca-ru-train with the vocoder's float64 phase code run on the CPU, so the
# rest can train on Apple MPS (which has no float64). Same arguments as the CLI.
import torch
import tiny_voca_ru.model as M
_orig = M._pulse_train_and_phase
def _pulse(f0, sample_rate, hop, limit=0.47, phase=None):
    if f0.device.type != "mps":
        return _orig(f0, sample_rate, hop, limit, phase)
    w, t = _orig(f0.cpu(), sample_rate, hop, limit, None if phase is None else phase.cpu())
    return w.to(f0.device), t.to(f0.device)
M._pulse_train_and_phase = _pulse
from tiny_voca_ru.train.train import main
main()
