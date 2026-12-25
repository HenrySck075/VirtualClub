#ifndef WIN32WINDOWFRAME_HPP
#define WIN32WINDOWFRAME_HPP

#ifdef Q_OS_WIN

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QtGlobal>

namespace Win32WindowFrame {

inline bool handleNativeEvent(void* message, qintptr* result) {
  const auto* nativeMessage = static_cast<const MSG*>(message);
  if (nativeMessage->message != WM_NCCALCSIZE) {
    return false;
  }

  RECT* clientRect = nativeMessage->wParam
      ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(nativeMessage->lParam)->rgrc[0]
      : reinterpret_cast<RECT*>(nativeMessage->lParam);

  if (IsZoomed(nativeMessage->hwnd)) {
    MONITORINFO monitorInfo{sizeof(MONITORINFO)};
    const HMONITOR monitor = MonitorFromWindow(
        nativeMessage->hwnd, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoW(monitor, &monitorInfo)) {
      return false;
    }
    *clientRect = monitorInfo.rcWork;
  }

  // Keep the caption style for native transitions, but make its area client-side.
  *result = 0;
  return true;
}

} // namespace Win32WindowFrame

#endif

#endif
