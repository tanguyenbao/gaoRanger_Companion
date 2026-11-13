"""Windows blur-behind for the translucent window (the 'glass' in glassmorphism)."""
from __future__ import annotations

import ctypes
import sys

_ACCENT_ENABLE_BLURBEHIND = 3
_WCA_ACCENT_POLICY = 19


class _AccentPolicy(ctypes.Structure):
    _fields_ = [
        ("accent_state", ctypes.c_int),
        ("accent_flags", ctypes.c_int),
        ("gradient_color", ctypes.c_uint),
        ("animation_id", ctypes.c_int),
    ]


class _WindowCompositionAttributeData(ctypes.Structure):
    _fields_ = [
        ("attribute", ctypes.c_int),
        ("data", ctypes.POINTER(_AccentPolicy)),
        ("size_of_data", ctypes.c_size_t),
    ]


def enable_blur_behind(window_handle: int) -> bool:
    """Blurs whatever is behind the window. Returns False when unsupported (the window stays translucent)."""
    if sys.platform != "win32":
        return False
    try:
        policy = _AccentPolicy(_ACCENT_ENABLE_BLURBEHIND, 0, 0, 0)
        data = _WindowCompositionAttributeData(_WCA_ACCENT_POLICY, ctypes.pointer(policy), ctypes.sizeof(policy))
        result = ctypes.windll.user32.SetWindowCompositionAttribute(int(window_handle), ctypes.byref(data))
        return bool(result)
    except (AttributeError, OSError):
        return False
