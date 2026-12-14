#pragma once

#include "utils/OnlineModsIndex.hpp"
#include <QWidget>

class QNetworkAccessManager;
class Router;

class OnlineModInfoScreen : public QWidget {
  Q_OBJECT
public:
  explicit OnlineModInfoScreen(Router* router, OnlineMod mod,
                               QWidget* parent = nullptr);

private:
  Router* m_router = nullptr;
  QNetworkAccessManager* m_nm = nullptr;
  OnlineMod m_mod;
};
