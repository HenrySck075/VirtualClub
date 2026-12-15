#pragma once

#include <functional>
#include <QFuture>

class QWidget;
class QSystemTrayIcon;

namespace TrayIcon {
  void setup(QWidget* mainWindow, std::function<QFuture<bool>()> confirmQuit);
  void updateTooltip();
  QSystemTrayIcon* get();
}
