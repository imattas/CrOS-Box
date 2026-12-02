"""Strict status-marker recognition for a shared kernel/userspace serial stream."""
import re


def exit_marker_present(data: bytes, label: str, code: int) -> bool:
    marker = re.escape(f'{label}_RC={code}:END'.encode('ascii'))
    # printk can acquire the console after echo writes the number but before its
    # newline. Require a complete terminated token: an interruption between the
    # digits of RC=10 must never be accepted as RC=1. Interruptions inside the
    # token remain failures; we do not try to reconstruct arbitrary serial text.
    end = rb'(?=[\r\n]|\[[ \t]*\d+\.\d+\])'
    return re.search(rb'(?:^|[\r\n])' + marker + end, data) is not None
