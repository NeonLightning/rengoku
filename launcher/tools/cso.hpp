#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTemporaryFile>
#include <QtEndian>
#include <algorithm>
#include <zlib.h>

// PSP CISO v1. Only expand a disc of the expected size. The caller must
// still verify the resulting ISO against the supported release's SHA-256.
namespace cso {
constexpr qint64 discSize = 178978816;
inline bool expand(QFile &source, QFile &output) {
  const auto h = source.read(24);
  if (h.size() != 24 || !h.startsWith("CISO") || quint8(h[20]) != 1)
    return false;
  auto word = [&](int i) {
    return qFromLittleEndian<quint32>(h.constData() + i);
  };
  const auto size = qFromLittleEndian<quint64>(h.constData() + 8);
  const auto block = word(16);
  const auto shift = quint8(h[21]);
  // Some early writers leave header_size zero.
  if ((word(4) != 24 && word(4) != 0) || size != discSize || shift > 16 ||
      block < 2048 || block > 1024 * 1024 || (block & (block - 1)))
    return false;
  const quint32 count = (size + block - 1) / block;
  const auto index = source.read(4 * (count + 1));
  if (index.size() != 4 * (count + 1))
    return false;
  auto entry = [&](quint32 i) {
    return qFromLittleEndian<quint32>(index.constData() + 4 * i);
  };
  auto offset = [&](quint32 i) {
    return qint64(entry(i) & 0x7fffffffU) << shift;
  };
  if (offset(0) < source.pos() || offset(count) > source.size() ||
      !source.seek(offset(0)))
    return false;

  // Incompressible raw DEFLATE can exceed the plain size (e.g. fixed
  // Huffman blocks). Bound the overhead separately from alignment padding.
  QByteArray packed(block + (1U << shift) + block / 7 + 64, Qt::Uninitialized);
  QByteArray decoded(block, Qt::Uninitialized);
  z_stream stream{};
  if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
    return false;
  const auto cleanup = qScopeGuard([&] { inflateEnd(&stream); });
  for (quint32 i = 0; i < count; ++i) {
    const auto span = offset(i + 1) - offset(i);
    const auto length = std::min<quint64>(block, size - quint64(i) * block);
    if (span <= 0 || span > packed.size() ||
        source.read(packed.data(), span) != span)
      return false;
    const char *data = packed.constData();
    if (entry(i) & 0x80000000U) {
      if (quint64(span) < length || quint64(span) - length >= (1U << shift))
        return false;
    } else {
      if (inflateReset(&stream) != Z_OK)
        return false;
      stream.next_in = reinterpret_cast<Bytef *>(packed.data());
      stream.avail_in = span;
      stream.next_out = reinterpret_cast<Bytef *>(decoded.data());
      stream.avail_out = block;
      if (inflate(&stream, Z_FINISH) != Z_STREAM_END ||
          stream.total_out != length || stream.avail_in >= (1U << shift))
        return false;
      data = decoded.constData();
    }
    if (output.write(data, length) != qint64(length))
      return false;
  }
  return output.flush();
}
} // namespace cso

// The translator always receives a closed, verified ISO. A failed import
// must never replace an existing disc, even on the already-built path.
namespace disc {
inline QByteArray digest(const QString &path) {
  QFile input(path);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!input.open(QIODevice::ReadOnly) || !hash.addData(&input))
    return {};
  return hash.result().toHex();
}

inline bool copy(const QString &from, const QString &to) {
  QFile input(from);
  QSaveFile output(to);
  if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
    return false;
  while (!input.atEnd()) {
    const auto chunk = input.read(1024 * 1024);
    if (chunk.isEmpty() || output.write(chunk) != chunk.size())
      return false;
  }
  return input.error() == QFileDevice::NoError && output.commit();
}

inline QString verifyAndImport(QString &source, const QString &retained) {
  const auto wrong =
      QStringLiteral("wrong-input game Select the verified US Rengoku disc "
                     "(ULUS10013), ISO or CISO v1.");
  const bool compressed = source.endsWith(".cso", Qt::CaseInsensitive);
  if (!QFileInfo(source).isFile() ||
      (!compressed && !source.endsWith(".iso", Qt::CaseInsensitive)))
    return wrong;
  QTemporaryFile expanded(QDir::tempPath() + "/rengoku-XXXXXX.iso");
  if (compressed) {
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly))
      return "Cannot read CSO: " + file.errorString();
    const auto header = file.peek(24);
    if (header.startsWith("ZISO") ||
        (header.size() >= 21 && header.startsWith("CISO") &&
         quint8(header[20]) != 1))
      return "wrong-input game Unsupported CSO codec or version. Use CISO v1.";
    if (!expanded.open())
      return "Cannot create temporary ISO: " + expanded.errorString();
    if (!cso::expand(file, expanded)) {
      if (expanded.error() != QFileDevice::NoError)
        return "Cannot write temporary ISO: " + expanded.errorString();
      if (file.error() != QFileDevice::NoError)
        return "Cannot read CSO: " + file.errorString();
      return "wrong-input game Invalid or truncated CISO v1 disc.";
    }
    expanded.close();
  }
  const auto path = compressed ? expanded.fileName() : source;
  if (QFileInfo(path).size() != cso::discSize)
    return wrong;
  const auto hash = digest(path);
  if (hash.isEmpty())
    return "Cannot read disc for verification.";
  if (hash != RGL_DISC_SHA256)
    return wrong + " ISO SHA-256 mismatch.";
  if (compressed) {
    if (!retained.endsWith(".iso", Qt::CaseInsensitive) ||
        QFileInfo(retained).isSymLink() ||
        QFileInfo(source) == QFileInfo(retained))
      return "Invalid retained ISO destination.";
    if ((QFileInfo(retained).size() != cso::discSize ||
         digest(retained) != hash) &&
        (!QDir().mkpath(QFileInfo(retained).absolutePath()) ||
         !copy(path, retained)))
      return "Cannot retain the verified ISO. Check storage and permissions.";
    source = retained;
  }
  return {};
}
} // namespace disc
