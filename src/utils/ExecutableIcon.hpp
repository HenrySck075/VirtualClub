#pragma once

#include <QByteArray>
#include <filesystem>

namespace ExecutableIcon {
QByteArray extractWindowsExecutableIcon(const std::filesystem::path& executablePath);
}
