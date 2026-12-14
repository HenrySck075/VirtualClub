#pragma once  

#include <QMap>
#include <QString>
#include <any>
#include <functional>
#include <utility>
#include <QWidget>
#include <QStackedWidget>

using RouteParams = QMap<QString, QString>;

// Transition signature: takes outgoing widget, incoming widget, and a completion callback
using TransitionHandler = std::function<void(QString path, QWidget* outgoing, QWidget* incoming, std::function<void()> onFinished)>;
using RouteFactory = std::function<QWidget* (const RouteParams&)>;
using RouteFactoryWithArgs = std::function<QWidget* (const RouteParams&, const std::any&)>;

/// Mininal enough router widget to display and "navigate between" multiple widgets.
/// Handles "/path/:like/this/" but thats it
class Router : public QWidget {
    Q_OBJECT
public:
  explicit Router(QWidget* parent = nullptr);

  /// Add a route
  void addRoute(const QString& pattern,
                RouteFactory factory,
                TransitionHandler transition = nullptr);
  /// Same as addRoute, with an additional argument supplied to the factory by navigate()
  void addRoute(const QString& pattern,
                RouteFactoryWithArgs factory,
                TransitionHandler transition = nullptr);
  /// Same as addRoute, but with `factory` set to a function that returns `widget` directly
  ///
  /// Useful if the widget does not particularly depend on the route information
  void addFixedRoute(const QString& path,
                     QWidget* widget,
                     TransitionHandler transition = nullptr);

public slots:
  void navigate(const QString &path);

public:
  void navigate(const QString &path, const std::any& arguments);

private:
    struct RouteDefinition {
        QString pattern;
        RouteFactoryWithArgs factory;
        TransitionHandler transition;
        // this is just to determine if i should call deleteLater
        // on outgoing transition finished
        bool fixedPath = false;
    };

    struct RouteMatch {
        bool success = false;
        RouteParams params;
        RouteDefinition definition;
    };

    QList<RouteDefinition> m_routes;
    QStackedWidget *m_stack;
    QString m_currentPath;

    RouteMatch matchRoute(const QStringList &targetSegments);
};
