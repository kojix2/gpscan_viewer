#include "TreeReader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

#include <zlib.h>

namespace {

class GzipDevice final : public QIODevice {
public:
  explicit GzipDevice(QFile &source) : source(source) {
    initialized = inflateInit2(&stream, 15 + 16) == Z_OK;
    if (!initialized) {
      fail(QObject::tr("Failed to initialize gzip decoder."));
    } else {
      open(QIODevice::ReadOnly);
    }
  }

  ~GzipDevice() override {
    if (initialized) {
      inflateEnd(&stream);
    }
  }

  bool isSequential() const override { return true; }
  bool hasError() const { return failed; }

protected:
  qint64 readData(char *data, qint64 maxSize) override {
    const auto capacity = static_cast<uInt>(
        std::min<qint64>(maxSize, std::numeric_limits<uInt>::max()));
    stream.next_out = reinterpret_cast<Bytef *>(data);
    stream.avail_out = capacity;

    while (!failed && !finished && stream.avail_out > 0) {
      if (stream.avail_in == 0) {
        const auto n = sourceEof
                           ? 0
                           : source.read(reinterpret_cast<char *>(input.data()),
                                         input.size());
        if (n < 0) {
          fail(QObject::tr("Failed to read gzip data: %1")
                   .arg(source.errorString()));
          break;
        }
        if (n == 0) {
          sourceEof = true;
          if (atMemberEnd) {
            finished = true;
            break;
          }
          // The inflater can still have pending output after filling a buffer.
        } else {
          stream.next_in = input.data();
          stream.avail_in = static_cast<uInt>(n);
        }
      }

      if (atMemberEnd) {
        if (inflateReset(&stream) != Z_OK) {
          fail(QObject::tr("Failed to reset gzip decoder."));
          break;
        }
        atMemberEnd = false;
      }

      const int result = inflate(&stream, Z_NO_FLUSH);
      if (result == Z_STREAM_END) {
        atMemberEnd = true;
      } else if (result == Z_BUF_ERROR && sourceEof) {
        fail(QObject::tr("Incomplete gzip stream."));
      } else if (result != Z_OK) {
        fail(QObject::tr("Invalid gzip stream (code %1).").arg(result));
      }
    }

    const qint64 count = capacity - stream.avail_out;
    return count == 0 && failed ? -1 : count;
  }

  qint64 writeData(const char *, qint64) override { return -1; }

private:
  void fail(const QString &message) {
    setErrorString(message);
    failed = true;
  }

  QFile &source;
  z_stream stream{};
  std::array<Bytef, 64 * 1024> input;
  bool initialized = false;
  bool atMemberEnd = false;
  bool sourceEof = false;
  bool finished = false;
  bool failed = false;
};

// gpscan writes an XML 1.1 declaration, but its ordinary scan content fits
// XML 1.0. Adapt just the declaration and let Qt validate the rest as before.
class ScanXmlDevice final : public QIODevice {
public:
  explicit ScanXmlDevice(QIODevice &source) : source(source) {
    const QByteArray header = source.peek(1024);
    static const QRegularExpression version11(QStringLiteral(
        R"xml(\A(?:\xEF\xBB\xBF)?<\?xml[ \t\r\n]+version[ \t\r\n]*=[ \t\r\n]*(['"])1\.(1)\1(?=[ \t\r\n]|\?>))xml"));
    const auto match = version11.match(QString::fromLatin1(header));
    if (match.hasMatch()) {
      const auto count = match.capturedEnd(2);
      prefix = source.read(count);
      if (prefix.size() == count) {
        prefix[count - 1] = '0';
      }
    }
    open(QIODevice::ReadOnly);
  }

  bool isSequential() const override { return true; }

protected:
  qint64 readData(char *data, qint64 maxSize) override {
    const auto count = std::min<qint64>(maxSize, prefix.size() - prefixOffset);
    if (count > 0) {
      std::memcpy(data, prefix.constData() + prefixOffset, count);
      prefixOffset += count;
    }
    if (count == maxSize) {
      return count;
    }
    const auto read = source.read(data + count, maxSize - count);
    return read < 0 && count == 0 ? -1 : count + std::max<qint64>(0, read);
  }

  qint64 writeData(const char *, qint64) override { return -1; }

private:
  QIODevice &source;
  QByteArray prefix;
  qsizetype prefixOffset = 0;
};

TreeNode *readNode(QXmlStreamReader &xml, TreeNode *parent,
                   const QString &volumePath) {
  const bool isDir = xml.name() == QLatin1String("Folder");
  const auto attrs = xml.attributes();
  QString name = attrs.value(QLatin1String("name")).toString();
  const QString &pathStyleSource = volumePath.isEmpty() ? name : volumePath;
  const bool posixRoot = !parent && pathStyleSource.startsWith(u'/') &&
                         !pathStyleSource.startsWith(QLatin1String("//"));
  if (!parent && !volumePath.isEmpty()) {
    const QString volume =
        posixRoot ? volumePath : QDir::fromNativeSeparators(volumePath);
    if (name.isEmpty() || name == QLatin1String("/")) {
      name = volume;
    } else if (!(posixRoot ? name.startsWith(u'/')
                           : QDir::isAbsolutePath(name))) {
      const QString separator =
          volume.endsWith(u'/') ? QString() : QStringLiteral("/");
      name = volume + separator + name;
    }
  }
  if (name.isEmpty()) {
    xml.raiseError(QObject::tr("A scan entry is missing its name."));
    return nullptr;
  }

  quint64 size = 0;
  if (!isDir || attrs.hasAttribute(QLatin1String("size"))) {
    const auto value = attrs.value(QLatin1String("size")).trimmed();
    bool valid = false;
    size = value.toULongLong(&valid);
    if (!valid || value.startsWith(u'-')) {
      xml.raiseError(QObject::tr("Invalid size for scan entry %1.").arg(name));
      return nullptr;
    }
  }

  auto *node = new TreeNode();
  node->name = std::move(name);
  node->size = size;
  node->isDir = isDir;
  node->posixRoot = posixRoot;
  node->parent = parent;
  return node;
}

void readScanInfo(QXmlStreamReader &xml, TreeModel &model) {
  if (xml.attributes()
          .value(QLatin1String("fileSizeMeasure"))
          .compare(QLatin1String("tally"), Qt::CaseInsensitive) == 0) {
    model.setSizeMeasure(TreeModel::SizeMeasure::FileCount);
  }
  const QString volumePath =
      xml.attributes().value(QLatin1String("volumePath")).toString();

  while (xml.readNextStartElement()) {
    if (xml.name() != QLatin1String("Folder")) {
      if (xml.name() == QLatin1String("File")) {
        xml.raiseError(QObject::tr("The scan root must be a folder."));
        return;
      }
      xml.skipCurrentElement();
      continue;
    }
    if (model.root()) {
      xml.raiseError(
          QObject::tr("The scan contains more than one root folder."));
      return;
    }

    auto *root = readNode(xml, nullptr, volumePath);
    if (!root) {
      return;
    }
    model.setRoot(root);

    QVector<TreeNode *> folders{root};
    while (!folders.isEmpty() && !xml.hasError()) {
      if (!xml.readNextStartElement()) {
        folders.removeLast();
        continue;
      }
      if (xml.name() != QLatin1String("Folder") &&
          xml.name() != QLatin1String("File")) {
        xml.skipCurrentElement();
        continue;
      }

      TreeNode *parent = folders.last();
      TreeNode *child = readNode(xml, parent, {});
      if (!child) {
        return;
      }
      parent->children.push_back(child);
      if (child->isDir) {
        folders.push_back(child);
      } else if (xml.readNextStartElement()) {
        xml.raiseError(
            QObject::tr("A File element cannot contain other elements."));
        return;
      }
    }
  }
}

void readDocument(QXmlStreamReader &xml, TreeModel &model) {
  if (!xml.readNextStartElement()) {
    return;
  }
  if (xml.name() != QLatin1String("GrandPerspectiveScanDump")) {
    xml.raiseError(QObject::tr("Not a GrandPerspective scan document."));
    return;
  }

  bool seenScanInfo = false;
  while (xml.readNextStartElement()) {
    if (xml.name() != QLatin1String("ScanInfo")) {
      xml.skipCurrentElement();
    } else if (seenScanInfo) {
      xml.raiseError(
          QObject::tr("The document contains multiple ScanInfo elements."));
      return;
    } else {
      seenScanInfo = true;
      readScanInfo(xml, model);
    }
  }

  // Validate through EndDocument, including any trailing content.
  while (!xml.atEnd()) {
    xml.readNext();
  }
}

} // namespace

std::shared_ptr<TreeModel> TreeReader::readFromFile(const QString &path,
                                                    QString *errorOut) {
  auto fail = [&](const QString &message) -> std::shared_ptr<TreeModel> {
    if (errorOut) {
      *errorOut = message;
    }
    return nullptr;
  };
  if (errorOut) {
    errorOut->clear();
  }

  if (!QFileInfo(path).isFile()) {
    return fail(QObject::tr("Not a regular scan file: %1").arg(path));
  }
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return fail(QObject::tr("Failed to open file: %1").arg(file.errorString()));
  }

  const QByteArray header = file.peek(2);
  if (file.error() != QFileDevice::NoError) {
    return fail(QObject::tr("Failed to read file: %1").arg(file.errorString()));
  }
  if (header.isEmpty()) {
    return fail(QObject::tr("File is empty."));
  }

  std::unique_ptr<GzipDevice> gzip;
  if (header.startsWith("\x1f\x8b")) {
    gzip = std::make_unique<GzipDevice>(file);
    if (gzip->hasError()) {
      return fail(gzip->errorString());
    }
  }

  QIODevice &input = gzip ? static_cast<QIODevice &>(*gzip) : file;
  ScanXmlDevice scan(input);
  QXmlStreamReader xml(&scan);
  auto model = std::make_shared<TreeModel>();
  readDocument(xml, *model);

  if (gzip && !xml.hasError()) {
    // Ensure the final gzip checksum and any additional member are read.
    char tail[4096];
    while (gzip->read(tail, sizeof(tail)) > 0) {
    }
  }
  if (gzip && gzip->hasError()) {
    return fail(gzip->errorString());
  }
  if (file.error() != QFileDevice::NoError) {
    return fail(QObject::tr("Failed to read file: %1").arg(file.errorString()));
  }
  if (xml.hasError()) {
    return fail(QObject::tr("XML error at line %1, column %2: %3")
                    .arg(xml.lineNumber())
                    .arg(xml.columnNumber())
                    .arg(xml.errorString()));
  }
  if (!model->root()) {
    return fail(QObject::tr("No root folder found in ScanInfo."));
  }
  if (!model->computeDerivedSizes()) {
    return fail(QObject::tr("The total size of a folder is too large."));
  }
  return model;
}
