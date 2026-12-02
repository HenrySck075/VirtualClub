#ifndef SCREENS_ABOUT_H
#define SCREENS_ABOUT_H

#include <QWidget>

class Router;

class AboutScreen : public QWidget {
public:
  explicit AboutScreen(Router* router, QWidget* parent = nullptr);
};

#endif
