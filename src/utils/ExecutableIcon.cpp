#include "ExecutableIcon.hpp"

#include <QBuffer>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPixmap>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

#ifdef MVC_PE_PARSE_AVAILABLE
#include <pe-parse/parse.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

QByteArray encodePng(const QImage& image) {
  if (image.isNull()) {
    return {};
  }

  QByteArray png;
  QBuffer buffer(&png);
  if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
    return {};
  }
  return png;
}

#ifdef MVC_PE_PARSE_AVAILABLE
struct PEResource {
  std::uint32_t type;
  std::uint32_t name;
  std::uint32_t language;
  std::vector<std::uint8_t> data;
};

int collectResources(void* context, const peparse::resource& resource) {
  if (resource.buf == nullptr || resource.buf->buf == nullptr ||
      resource.buf->bufLen == 0) {
    return 0;
  }

  auto& resources = *static_cast<std::vector<PEResource>*>(context);
  if (resource.type != 3 && resource.type != 14) {
    return 0;
  }
  resources.push_back({
    resource.type,
    resource.name,
    resource.lang,
    std::vector<std::uint8_t>(resource.buf->buf,
                              resource.buf->buf + resource.buf->bufLen)
  });
  return 0;
}

std::uint16_t read16(const std::uint8_t* bytes) {
  return static_cast<std::uint16_t>(bytes[0]) |
         static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8);
}

void write16(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::uint8_t>(value & 0xff);
  bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xff);
}

void write32(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t i = 0; i < 4; ++i) {
    bytes[offset + i] = static_cast<std::uint8_t>((value >> (i * 8)) & 0xff);
  }
}

struct IconCandidate {
  std::array<std::uint8_t, 14> entry;
  std::vector<std::uint8_t> image;
  std::tuple<std::uint32_t, std::uint16_t, std::size_t> score;
};

QByteArray extractIconFromPE(const std::filesystem::path& executablePath) {
  static std::mutex parserMutex;
  const std::lock_guard lock(parserMutex);

  const auto path = executablePath.string();
  std::unique_ptr<peparse::parsed_pe, decltype(&peparse::DestructParsedPE)> pe(
    peparse::ParsePEFromFile(path.c_str()), &peparse::DestructParsedPE);
  if (!pe) {
    return {};
  }

  std::vector<PEResource> resources;
  peparse::IterRsrc(pe.get(), collectResources, &resources);

  std::optional<IconCandidate> best;
  for (const auto& group : resources) {
    if (group.type != 14 || group.data.size() < 6 ||
        read16(group.data.data() + 2) != 1) {
      continue;
    }

    const auto entryCount = read16(group.data.data() + 4);
    if (entryCount > (group.data.size() - 6) / 14) {
      continue;
    }

    for (std::size_t i = 0; i < entryCount; ++i) {
      const auto* entry = group.data.data() + 6 + i * 14;
      const auto iconId = read16(entry + 12);
      const PEResource* image = nullptr;
      for (const auto& candidate : resources) {
        if (candidate.type != 3 || candidate.name != iconId) {
          continue;
        }
        if (candidate.language == group.language) {
          image = &candidate;
          break;
        }
        if (image == nullptr) {
          image = &candidate;
        }
      }
      if (image == nullptr || image->data.empty()) {
        continue;
      }

      const auto width = entry[0] == 0 ? 256u : entry[0];
      const auto height = entry[1] == 0 ? 256u : entry[1];
      const auto bitDepth = read16(entry + 6);
      const auto score = std::make_tuple(width * height, bitDepth, image->data.size());
      if (!best || score > best->score) {
        IconCandidate selected {
          {},
          image->data,
          score
        };
        std::copy_n(entry, selected.entry.size(), selected.entry.begin());
        best = std::move(selected);
      }
    }
  }

  if (!best || best->image.size() > std::numeric_limits<std::uint32_t>::max() ||
      best->image.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) - 22) {
    return {};
  }

  std::vector<std::uint8_t> ico(22, 0);
  write16(ico, 2, 1);
  write16(ico, 4, 1);
  std::copy_n(best->entry.begin(), 8, ico.begin() + 6);
  write32(ico, 14, static_cast<std::uint32_t>(best->image.size()));
  write32(ico, 18, 22);
  ico.insert(ico.end(), best->image.begin(), best->image.end());

  QByteArray iconData(reinterpret_cast<const char*>(ico.data()),
                      static_cast<qsizetype>(ico.size()));
  QBuffer buffer(&iconData);
  if (!buffer.open(QIODevice::ReadOnly)) {
    return {};
  }
  QImageReader reader(&buffer, "ico");
  return encodePng(reader.read());
}
#endif

} // namespace

QByteArray ExecutableIcon::extractWindowsExecutableIcon(
    const std::filesystem::path& executablePath) {
  std::error_code error;
  if (!std::filesystem::is_regular_file(executablePath, error) || error) {
    return {};
  }

#ifdef MVC_PE_PARSE_AVAILABLE
  return extractIconFromPE(executablePath);
#elif defined(Q_OS_WIN)
  const auto windowsPath = executablePath.wstring();
  if (ExtractIconExW(windowsPath.c_str(), -1, nullptr, nullptr, 0) == 0) {
    return {};
  }
  const auto icon = QFileIconProvider().icon(
      QFileInfo(QString::fromStdWString(windowsPath)));
  return encodePng(icon.pixmap(512, 512).toImage());
#else
  return {};
#endif
}
