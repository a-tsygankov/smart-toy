"""Starts Neutrino-2's own server on an NVIDIA card with 8 GB under Windows.

Written and measured on Andrey's laptop (RTX 2000 Ada, 8 GB) on December 24, 2026.
It changes two things in its own process; the installed package stays as it is:

1. Windows' CUDA reports about 7.4 GB free when 7.9 GB can be used, and Neutrino-2
   then refuses to start. EXTRA_MIB (700) is added to the reported number.
2. The engine leaves too little memory to keep the toy's instructions (about 4,500
   tokens), so it would read them again for every answer. PREFIX_MIB (400) keeps
   them: about 5 s an answer instead of 10. 720 overfills the card.

It relies on the inside of fermion-research 0.3.23, the version in cli/models.json.
Use: python neutrino-8gb.py [options of fermion serve]
"""
import os
import sys

import torch

EXTRA = int(float(os.environ.get("EXTRA_MIB", "700")) * 2**20)
real = torch.cuda.mem_get_info


def mem_get_info(device=None):
    free, total = real(device)
    return min(total, free + EXTRA), total


torch.cuda.mem_get_info = mem_get_info
torch.cuda.memory.mem_get_info = mem_get_info

PREFIX = int(float(os.environ.get("PREFIX_MIB", "400")) * 2**20)
if PREFIX:
    from fermion._neutrino2._gpu import _model as _pm

    _put, _look = _pm.TenantPrefixCache.put, _pm.TenantPrefixCache.lookup_longest
    _asked = [0]

    def _lookup(self, name, sha, ids):
        _asked[0] = len(ids)
        found = _look(self, name, sha, ids)
        if not found[0] and self._entries:  # other instructions: make room before reading them
            self._entries.clear()
            self.cur_bytes = 0
            torch.cuda.empty_cache()
        return found

    # Only the instructions are kept, which stay the same, not each whole question.
    def _put_instructions(self, name, sha, ids, *rest):
        if len(ids) < _asked[0]:
            self.max_bytes = PREFIX
            return _put(self, name, sha, ids, *rest)

    _pm.TenantPrefixCache.put, _pm.TenantPrefixCache.lookup_longest = _put_instructions, _lookup

    # Keep what all of the toy's questions begin with, not one child's version of it.
    from fermion._neutrino2 import runtime as _rt

    _Tok = next(c for c in vars(_rt).values() if isinstance(c, type) and "encode_messages_with_prefix" in vars(c))
    _enc, _base = _Tok.encode_messages_with_prefix, [None]

    def _encode(self, *a, **k):
        ids, own = _enc(self, *a, **k)
        same = 0
        if _base[0]:
            for x, y in zip(_base[0], ids[:-1]):
                if x != y:
                    break
                same += 1
        if same < 2048:
            _base[0] = list(ids)
            return ids, own
        _base[0] = _base[0][:same]
        return ids, same

    _Tok.encode_messages_with_prefix = _encode

from fermion.cli import main  # noqa: E402  after the changes above

sys.argv = ["fermion", "serve", "neutrino-2", *sys.argv[1:]]
sys.exit(main())
