#pragma once
// Moldura própria das janelas principais no Windows (Tonalify, IndieTonal e Tonal Hub).
//
// A barra de título é desenhada em QML (WindowTitleBar.qml), nas cores do app. A janela é
// criada sem moldura (Qt::FramelessWindowHint) e aqui recebe de volta os estilos nativos de
// uma janela comum (WS_THICKFRAME, WS_CAPTION, minimizar/maximizar, menu do sistema). Com
// WM_NCCALCSIZE a área cliente ocupa a janela inteira, então nada da moldura do Windows
// aparece, mas o sistema continua tratando a janela como uma janela normal: Aero Snap,
// redimensionar pelas bordas, sombra, animações, Win+setas, minimizar pelo ícone da barra de
// tarefas e maximizar dentro da área de trabalho (sem cobrir a barra de tarefas).
//
// Arrastar e o duplo clique ficam na barra QML (startSystemMove / showMaximized); aqui só se
// devolvem as bordas de redimensionamento em WM_NCHITTEST.
#include <algorithm>
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QWindow>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace tonal {

class WindowFrame : public QAbstractNativeEventFilter {
public:
  // Liga a moldura própria na janela. Chamar depois de engine.load(), antes de mostrar a janela.
  static void install(QWindow *window) {
#ifdef _WIN32
    if (!window || !(window->flags() & Qt::FramelessWindowHint))
      return;
    static WindowFrame filter;
    if (!filter.m_installed) {
      QCoreApplication::instance()->installNativeEventFilter(&filter);
      filter.m_installed = true;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (filter.m_count < kMaxWindows)
      filter.m_windows[filter.m_count++] = hwnd;
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    style |= WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    SetWindowLongPtrW(hwnd, GWL_STYLE, style);
    // 1 px de moldura estendida devolve a sombra do DWM; o conteúdo cobre esse pixel.
    const MARGINS margins{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(hwnd, &margins);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
#else
    Q_UNUSED(window);
#endif
  }

  // Segunda instância: traz a janela para a frente sem desfazer o estado (antes showNormal()
  // desmaximizava a janela). Minimizada, volta ao estado anterior (maximizada ou normal).
  static void bringToFront(QWindow *window) {
    if (!window)
      return;
    if (window->windowStates() & Qt::WindowMinimized)
      window->setWindowStates(window->windowStates() & ~Qt::WindowMinimized);
    if (!window->isVisible())
      window->show();
    window->raise();
    window->requestActivate();
  }

  bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override {
#ifdef _WIN32
    if (type != "windows_generic_MSG" || !message)
      return false;
    auto *msg = static_cast<MSG *>(message);
    if (!owns(msg->hwnd))
      return false;
    switch (msg->message) {
    case WM_NCCALCSIZE: {
      if (!msg->wParam)
        return false;
      auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
      if (IsZoomed(msg->hwnd)) {
        // Maximizada, o Windows estende a janela além do monitor pela espessura da moldura:
        // a área útil vira exatamente a área de trabalho do monitor.
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST), &info)) {
          RECT &client = params->rgrc[0];
          client.left = (std::max)(client.left, info.rcWork.left);
          client.top = (std::max)(client.top, info.rcWork.top);
          client.right = (std::min)(client.right, info.rcWork.right);
          client.bottom = (std::min)(client.bottom, info.rcWork.bottom);
        }
      }
      *result = 0;
      return true;
    }
    case WM_NCHITTEST: {
      if (IsZoomed(msg->hwnd) || IsIconic(msg->hwnd))
        return false;
      RECT window{};
      GetWindowRect(msg->hwnd, &window);
      const int x = GET_X_LPARAM(msg->lParam), y = GET_Y_LPARAM(msg->lParam);
      const UINT dpi = GetDpiForWindow(msg->hwnd);
      const int edge = MulDiv(6, dpi ? int(dpi) : 96, 96);
      const bool left = x < window.left + edge, right = x >= window.right - edge;
      const bool top = y < window.top + edge, bottom = y >= window.bottom - edge;
      LRESULT hit = 0;
      if (top && left) hit = HTTOPLEFT;
      else if (top && right) hit = HTTOPRIGHT;
      else if (bottom && left) hit = HTBOTTOMLEFT;
      else if (bottom && right) hit = HTBOTTOMRIGHT;
      else if (left) hit = HTLEFT;
      else if (right) hit = HTRIGHT;
      else if (top) hit = HTTOP;
      else if (bottom) hit = HTBOTTOM;
      if (!hit)
        return false;
      *result = hit;
      return true;
    }
    default:
      return false;
    }
#else
    Q_UNUSED(type);
    Q_UNUSED(message);
    Q_UNUSED(result);
    return false;
#endif
  }

private:
#ifdef _WIN32
  static constexpr int kMaxWindows = 4;
  HWND m_windows[kMaxWindows]{};
  int m_count = 0;
  bool m_installed = false;
  bool owns(HWND hwnd) const {
    for (int i = 0; i < m_count; ++i)
      if (m_windows[i] == hwnd)
        return true;
    return false;
  }
#endif
};

} // namespace tonal
