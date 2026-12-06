#include "TreeReader.h"

#include <QDir>
#include <QFile>
#include <QXmlStreamReader>

#include <zlib.h>

static bool isGzipData(const QByteArray &data) {
  return data.size() >= 2 && static_cast<unsigned char>(data[0]) == 0x1f &&
         static_cast<unsigned char>(data[1]) == 0x8b;
}

static QByteArray inflateGzip(const QByteArray &compressed, QString *errorOut) {
  if (compressed.isEmpty()) {
    return QByteArray();
  }

  z_stream stream;
  std::memset(&stream, 0, sizeof(stream));

  int initResult = inflateInit2(&stream, 15 + 16);
  if (initResult != Z_OK) {
    if (errorOut) {
      *errorOut = QObject::tr("Failed to initialize gzip decoder.");
    }
    return QByteArray();
  }

  stream.next_in =
      reinterpret_cast<Bytef *>(const_cast<char *>(compressed.data()));
  stream.avail_in = static_cast<uInt>(compressed.size());

  QByteArray output;
  const int chunkSize = 64 * 1024;
  int inflateResult = Z_OK;

  while (inflateResult == Z_OK) {
    int oldSize = output.size();
    output.resize(oldSize + chunkSize);
    stream.next_out = reinterpret_cast<Bytef *>(output.data() + oldSize);
    stream.avail_out = static_cast<uInt>(chunkSize);

    inflateResult = inflate(&stream, Z_NO_FLUSH);
    if (inflateResult != Z_OK && inflateResult != Z_STREAM_END) {
      if (errorOut) {
        *errorOut = QObject::tr("Failed to decompress gzip data (code %1).")
                        .arg(inflateResult);
      }
      inflateEnd(&stream);
      return QByteArray();
    }

    int produced = chunkSize - static_cast<int>(stream.avail_out);
    output.resize(oldSize + produced);
  }

  inflateEnd(&stream);
  return output;
}

namespace {

TreeNode *readNode(QXmlStreamReader &xml, TreeNode *parent,
                   const QString &volumePath) {
  const bool isDir = xml.name() == QLatin1String("Folder");
  const auto attrs = xml.attributes();
  QString name = attrs.value(QLatin1String("name")).toString();
  if (!parent && !volumePath.isEmpty()) {
    if (name.isEmpty() || name == QLatin1String("/")) {
      name = volumePath;
    } else if (!QDir::isAbsolutePath(name)) {
      name = QDir(volumePath).filePath(name);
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
  node->parent = parent;
  return node;
}

void readScanInfo(QXmlStreamReader &xml, TreeModel &model) {
  QString volumePath =
      xml.attributes().value(QLatin1String("volumePath")).toString();
  if (!volumePath.isEmpty()) {
    volumePath = QDir::cleanPath(volumePath);
  }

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
      xml.raiseError(QObject::tr("The scan contains more than one root folder."));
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
        xml.raiseError(QObject::tr("A File element cannot contain other elements."));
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
      xml.raiseError(QObject::tr("The document contains multiple ScanInfo elements."));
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

  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return fail(QObject::tr("Failed to open file: %1").arg(file.errorString()));
  }

  const QByteArray rawData = file.readAll();
  if (file.error() != QFileDevice::NoError) {
    return fail(QObject::tr("Failed to read file: %1").arg(file.errorString()));
  }
  if (rawData.isEmpty()) {
    return fail(QObject::tr("File is empty."));
  }

  QByteArray xmlData;
  if (isGzipData(rawData)) {
    QString decompressError;
    xmlData = inflateGzip(rawData, &decompressError);
    if (xmlData.isEmpty()) {
      return fail(decompressError.isEmpty()
                      ? QObject::tr("Failed to decompress file.")
                      : decompressError);
    }
  } else {
    xmlData = rawData;
  }

  QXmlStreamReader xml(xmlData);
  auto model = std::make_shared<TreeModel>();
  readDocument(xml, *model);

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
