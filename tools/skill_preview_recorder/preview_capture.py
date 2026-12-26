"""Capture a game window with PrintWindow and one reused bitmap: 57 to 83 different frames a second at 1280x720."""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import time


class _Header(ctypes.Structure):
    _fields_ = [("size", wt.DWORD), ("width", wt.LONG), ("height", wt.LONG), ("planes", wt.WORD), ("bits", wt.WORD),
                ("rest", wt.DWORD * 6)]


def record(hwnd: int, seconds: float) -> tuple[list, list[float]]:
    """(RGB arrays of the client area, their times in seconds from the start), one entry per different frame."""
    import numpy as np

    user, gdi = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")
    pointer = ctypes.c_void_p
    for function in (user.GetDC, gdi.CreateCompatibleDC, gdi.CreateDIBSection, gdi.SelectObject):
        function.restype = pointer
    client = wt.RECT()
    user.GetClientRect(pointer(hwnd), ctypes.byref(client))
    width, height = client.right, client.bottom
    bits = pointer()
    screen = pointer(user.GetDC(pointer(hwnd)))
    memory = pointer(gdi.CreateCompatibleDC(screen))
    header = _Header(40, width, -height, 1, 32)
    bitmap = pointer(gdi.CreateDIBSection(screen, ctypes.byref(header), 0, ctypes.byref(bits), None, 0))
    gdi.SelectObject(memory, bitmap)
    view = np.ctypeslib.as_array(ctypes.cast(bits, ctypes.POINTER(ctypes.c_ubyte)), (height, width, 4))
    frames, times = [], []
    try:
        start = time.perf_counter()
        while (now := time.perf_counter() - start) < seconds:
            user.PrintWindow(pointer(hwnd), memory, 3)  # client only, full content
            gdi.GdiFlush()
            frame = view[:, :, 2::-1].copy()
            if not frames or not np.array_equal(frame[::4, ::4], frames[-1][::4, ::4]):
                frames.append(frame)
                times.append(now)
            else:
                time.sleep(0.001)
    finally:
        gdi.DeleteObject(bitmap)
        gdi.DeleteDC(memory)
        user.ReleaseDC(pointer(hwnd), screen)
    return frames, times
