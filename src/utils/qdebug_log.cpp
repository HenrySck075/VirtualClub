#include "qdebug_log.hpp"

QDebug operator<<(QDebug debug, const py::object &obj) {
  QDebugStateSaver saver(debug);
  debug.nospace() << "py::object(";
  try {
    auto repr = py::str(obj.attr("__repr__")());
    debug.nospace() << QString::fromStdString(repr.cast<std::string>());
  } catch (const std::exception &e) {
    debug.nospace() << "Error calling __repr__: " << e.what();
  }
  debug.nospace() << ")";
  return debug;
}
