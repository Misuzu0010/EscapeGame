"""放大任务日志 Designer 窗口；画布缩放请用 Designer 工具栏按钮。"""
import ctypes
from ctypes import wintypes
import time

user = ctypes.windll.user32
windows = []

@ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
def collect(handle, _):
    title = ctypes.create_unicode_buffer(1024)
    user.GetWindowTextW(handle, title, 1024)
    if user.IsWindowVisible(handle) and 'WBP_QuestJournal' in title.value:
        windows.append((handle, title.value))
    return True

user.EnumWindows(collect, 0)
if not windows:
    raise RuntimeError('任务日志 Designer 窗口未打开。')
handle, title = windows[0]
user.ShowWindow(handle, 3)
user.SetForegroundWindow(handle)
time.sleep(.5)
rect = wintypes.RECT()
user.GetWindowRect(handle, ctypes.byref(rect))
user.SetCursorPos(rect.left + (rect.right-rect.left)//2, rect.top + (rect.bottom-rect.top)//2)
print(title, rect.left, rect.top, rect.right, rect.bottom)
