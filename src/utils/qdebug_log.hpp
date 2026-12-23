#pragma once

#undef slots
#include <pybind11/embed.h>
#include <QDebug>

namespace py = pybind11;

QDebug operator<<(QDebug debug, const py::object &obj);
