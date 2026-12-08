#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstring>
#include <iostream>

#include <zlib.h>

#include "TreeLayout.h"
#include "TreeModel.h"
#include "TreeReader.h"
#include "Utils.h"

namespace {

bool expectTrue(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "[FAIL] " << message << "\n";
    return false;
  }
  return true;
}

QByteArray sampleXml() {
  return QByteArray(
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<GrandPerspectiveScanDump appVersion=\"3.6.2\" formatVersion=\"7\">\n"
      "  <ScanInfo volumePath=\"/\" volumeSize=\"100\" freeSpace=\"0\" "
      "scanTime=\"2026-01-20 00:00:00 +0000\" fileSizeMeasure=\"logical\">\n"
      "    <Folder name=\"/\">\n"
      "      <File name=\"fileA\" size=\"60\" />\n"
      "      <File name=\"fileB\" size=\"40\" />\n"
      "    </Folder>\n"
      "  </ScanInfo>\n"
      "</GrandPerspectiveScanDump>\n");
}

QString writeTempFile(const QTemporaryDir &dir, const QString &name,
                      const QByteArray &data) {
  QString path = dir.path() + "/" + name;
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return QString();
  }
  file.write(data);
  file.close();
  return path;
}

QByteArray gzipCompress(const QByteArray &data) {
  z_stream stream;
  std::memset(&stream, 0, sizeof(stream));

  if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK) {
    return QByteArray();
  }

  QByteArray output;
  const int chunkSize = 64 * 1024;
  stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.data()));
  stream.avail_in = static_cast<uInt>(data.size());

  int deflateResult = Z_OK;
  while (deflateResult != Z_STREAM_END) {
    int oldSize = output.size();
    output.resize(oldSize + chunkSize);
    stream.next_out = reinterpret_cast<Bytef *>(output.data() + oldSize);
    stream.avail_out = static_cast<uInt>(chunkSize);

    deflateResult = deflate(&stream, Z_FINISH);
    if (deflateResult != Z_OK && deflateResult != Z_STREAM_END) {
      deflateEnd(&stream);
      return QByteArray();
    }

    int produced = chunkSize - static_cast<int>(stream.avail_out);
    output.resize(oldSize + produced);
  }

  deflateEnd(&stream);
  return output;
}

bool testTreeLayout() {
  auto *root = new TreeNode();
  root->name = "/";
  root->isDir = true;

  auto *childA = new TreeNode();
  childA->name = "A";
  childA->size = 60;
  childA->isDir = false;
  childA->parent = root;

  auto *childB = new TreeNode();
  childB->name = "B";
  childB->size = 40;
  childB->isDir = false;
  childB->parent = root;

  root->children = {childA, childB};
  TreeLayout::layout(root, QRectF(0, 0, 100, 100));

  bool ok = true;
  ok &= expectTrue(childA->rect.width() > 0.0, "childA width > 0");
  ok &= expectTrue(childA->rect.height() > 0.0, "childA height > 0");
  ok &= expectTrue(childB->rect.width() > 0.0, "childB width > 0");
  ok &= expectTrue(childB->rect.height() > 0.0, "childB height > 0");
  ok &= expectTrue(!childA->rect.intersects(childB->rect),
                   "children do not overlap");
  ok &= expectTrue(root->rect.contains(childA->rect), "root contains childA");
  ok &= expectTrue(root->rect.contains(childB->rect), "root contains childB");

  // Orientation check (GrandPerspective-compatible): larger item should be
  // placed towards the top-left compared to smaller items.
  ok &= expectTrue(childA->rect.center().x() < childB->rect.center().x(),
                   "A is left of B");

  // Vertical split case: larger item should be above smaller item.
  TreeLayout::layout(root, QRectF(0, 0, 50, 100));
  ok &= expectTrue(childA->rect.center().y() < childB->rect.center().y(),
                   "A is above B");

  TreeModel::deleteSubtree(root);
  return ok;
}

bool testTreeReaderXml() {
  QTemporaryDir dir;
  if (!dir.isValid()) {
    return expectTrue(false, "temporary directory valid");
  }

  QString path = writeTempFile(dir, "sample.xml", sampleXml());
  if (path.isEmpty()) {
    return expectTrue(false, "write sample xml");
  }

  QString error;
  auto model = TreeReader::readFromFile(path, &error);
  bool ok = expectTrue(model != nullptr, "parse xml") &&
            expectTrue(model->root() != nullptr, "root exists") &&
            expectTrue(model->root()->children.size() == 2, "child count == 2");
  return ok;
}

bool testTreeReaderGzip() {
  QTemporaryDir dir;
  if (!dir.isValid()) {
    return expectTrue(false, "temporary directory valid");
  }

  QByteArray compressed = gzipCompress(sampleXml());
  if (compressed.isEmpty()) {
    return expectTrue(false, "gzip compress sample xml");
  }

  QString path = writeTempFile(dir, "sample.gpscan", compressed);
  if (path.isEmpty()) {
    return expectTrue(false, "write sample gpscan");
  }

  QString error;
  auto model = TreeReader::readFromFile(path, &error);
  bool ok = expectTrue(model != nullptr, "parse gpscan") &&
            expectTrue(model->root() != nullptr, "root exists") &&
            expectTrue(model->root()->children.size() == 2, "child count == 2");

  QByteArray xml = sampleXml();
  const auto split = xml.indexOf("fileA") + 1;
  QByteArray members = gzipCompress(xml.left(split)) +
                       gzipCompress(xml.mid(split)) +
                       gzipCompress(QByteArray(100000, ' '));
  auto read = [&](const QByteArray &data) {
    const auto file = writeTempFile(dir, "members.gpscan", data);
    return TreeReader::readFromFile(file, &error);
  };
  ok &= expectTrue(read(members) != nullptr, "read XML across gzip members");
  ok &= expectTrue(!read(members.chopped(1)) && error.contains("gzip"),
                   "reject truncated final gzip member");
  ok &= expectTrue(!read(compressed + "trailing garbage") &&
                       error.contains("gzip"),
                   "reject trailing non-gzip data");
  ok &= expectTrue(!read(compressed + gzipCompress("<Other/>")) &&
                       error.contains("XML"),
                   "validate XML after the first gzip member");

  QByteArray comment(300000, ' ');
  quint32 seed = 42;
  for (char &c : comment) {
    seed = seed * 1664525u + 1013904223u;
    c = 'a' + ((seed >> 16) % 26);
  }
  const auto large = gzipCompress(xml + "<!--" + comment + "-->");
  ok &= expectTrue(large.size() > 64 * 1024 && read(large) != nullptr,
                   "read gzip data spanning multiple input buffers");
  compressed[compressed.size() - 8] = compressed.at(compressed.size() - 8) ^ 1;
  ok &= expectTrue(!read(compressed) && error.contains("gzip"),
                   "reject an invalid gzip checksum");
  return ok;
}

QByteArray scanXml(const QByteArray &tree,
                   const QByteArray &scanAttributes = {}) {
  return "<GrandPerspectiveScanDump><ScanInfo " + scanAttributes + ">" + tree +
         "</ScanInfo></GrandPerspectiveScanDump>";
}

bool testGpscanXml11() {
  QTemporaryDir dir;
  if (!dir.isValid()) {
    return expectTrue(false, "temporary directory valid");
  }

  const QByteArray tree = scanXml("<Folder name=\"project dir\"><File name=\"a "
                                  "&amp; b.txt\" size=\"42\"/></Folder>",
                                  "volumePath=\"/media\"");
  const QByteArray declaration = "<?xml version=\"1.1\" encoding=\"UTF-8\"?>";
  QString error;
  auto read = [&](const QByteArray &data) {
    return TreeReader::readFromFile(writeTempFile(dir, "gpscan-output", data),
                                    &error);
  };
  const auto model = read(gzipCompress(declaration + "\n" + tree));
  bool ok = expectTrue(model && model->root()->name == "/media/project dir" &&
                           model->root()->children.first()->name == "a & b.txt",
                       "open the XML 1.1 format emitted by gpscan");
  ok &=
      expectTrue(read("\xef\xbb\xbf<?xml\nversion = '1.1'?>" + tree) != nullptr,
                 "read an XML 1.1 declaration with BOM and single quotes");
  ok &= expectTrue(!read("<?xml version=\"1.2\"?>" + tree),
                   "do not silently accept unknown XML versions");

  const QByteArray linuxTree = scanXml(
      R"(<Folder name="C:\data"><File name="report:&#x65E5;.txt" size="42"/></Folder>)",
      "volumePath=\"/mnt/archive\"");
  const QByteArray linuxXml = declaration + linuxTree;
  for (const auto &data : {linuxXml, gzipCompress(linuxXml)}) {
    const auto scan = read(data);
    if (!expectTrue(scan != nullptr,
                    "open a Linux scan in XML and gzip formats")) {
      ok = false;
      continue;
    }
    const auto *file = scan->root()->children.first();
    ok &= expectTrue(
        Utils::buildFullPath(file) ==
            QStringLiteral("/mnt/archive/C:\\data/report:\u65E5.txt"),
        "preserve Linux filenames and volume-relative paths");
  }
#ifdef Q_OS_WIN
  const auto posixDoubleSlash = read(scanXml(
      R"(<Folder name="//server/share"><File name="report.txt" size="42"/></Folder>)",
      "volumePath=\"/\""));
  ok &= expectTrue(
      posixDoubleSlash &&
          Utils::localPath(posixDoubleSlash->root()->children.first())
              .isEmpty(),
      "POSIX scan paths do not enable Windows filesystem actions");
#endif
  return ok;
}

bool testTreeReaderValidation() {
  QTemporaryDir dir;
  if (!dir.isValid()) {
    return expectTrue(false, "temporary directory valid");
  }

  auto read = [&](const QByteArray &data, QString *error) {
    return TreeReader::readFromFile(writeTempFile(dir, "scan.xml", data),
                                    error);
  };
  const QVector<QByteArray> invalid = {
      "<Other><Folder name=\"folder\"/></Other>",
      "<GrandPerspectiveScanDump><Folder "
      "name=\"folder\"/></GrandPerspectiveScanDump>",
      "<GrandPerspectiveScanDump><ScanInfo><Folder name=\"a\"/></ScanInfo>"
      "<ScanInfo><Folder name=\"b\"/></ScanInfo></GrandPerspectiveScanDump>",
      scanXml("<Folder name=\"a\"/><Folder name=\"b\"/>"),
      scanXml("<File name=\"a\" size=\"1\"/>"),
      scanXml(
          "<Folder name=\"a\"><File name=\"b\" size=\"1\"><Folder name=\"c\"/>"
          "</File></Folder>"),
      scanXml("<Folder name=\"a\"><File name=\"b\"/></Folder>"),
      scanXml("<Folder name=\"a\"><File size=\"1\"/></Folder>"),
      scanXml("<Folder name=\"a\"><File name=\"b\" size=\"-1\"/></Folder>"),
      scanXml("<Folder name=\"a\"><File name=\"b\" "
              "size=\"18446744073709551616\"/></Folder>"),
      scanXml(
          "<Folder name=\"a\"><File name=\"b\" size=\"18446744073709551615\"/>"
          "<File name=\"c\" size=\"1\"/></Folder>"),
      scanXml("<Folder name=\"a\"><File name=\"b\" size=\"1\"></Folder>"),
      scanXml("<Folder name=\"a\"/>") + "<Extra/>",
  };

  bool ok = true;
  for (const auto &data : invalid) {
    QString error;
    const auto model = read(data, &error);
    if (model || error.isEmpty()) {
      std::cerr << "[FAIL] accepted invalid scan: " << data.constData() << "\n";
      ok = false;
    }
  }

  QString error = "stale";
  const auto model = read(
      scanXml("<ScanComments><Folder name=\"metadata\"/></ScanComments>"
              "<Folder name=\" dir \"><File name=\"&lt;a&gt;\" size=\"0\"/>"
              "<Folder name=\"subfolder\"><File name=\"b\" "
              "size=\"9\"/></Folder></Folder>",
              "volumePath=\"/volume/\""),
      &error);
  ok &= expectTrue(model && error.isEmpty(),
                   "optional metadata and escaped names");
  if (model) {
    const auto *root = model->root();
    ok &= expectTrue(root->name == "/volume/ dir ",
                     "preserve whitespace in root path");
    ok &= expectTrue(root->size == 9, "derive size from descendants");
    ok &= expectTrue(root->children.size() == 2 &&
                         root->children.first()->name == "<a>",
                     "metadata folder is not included in the scan tree");
  }
  const auto relative = read(scanXml("<Folder name=\"folder\"/>"), &error);
  ok &= expectTrue(relative && relative->root()->name == "folder",
                   "missing volume path does not invent an absolute path");
  return ok;
}

bool testFormatSize() {
  bool ok = true;
  ok &= expectTrue(Utils::formatSize(0) == "0 B", "formatSize(0)");
  ok &= expectTrue(Utils::formatSize(512) == "512 B", "formatSize(512)");
  ok &= expectTrue(Utils::formatSize(1024) == "1.00 KB", "formatSize(1024)");
  ok &= expectTrue(Utils::formatSize(1536) == "1.50 KB", "formatSize(1536)");
  ok &= expectTrue(Utils::formatSize(1048576) == "1.00 MB", "formatSize(1MB)");
  ok &=
      expectTrue(Utils::formatSize(1073741824) == "1.00 GB", "formatSize(1GB)");
  return ok;
}

bool testBuildFullPath() {
  auto *root = new TreeNode();
  root->name = "/";
  root->isDir = true;

  auto *home = new TreeNode();
  home->name = "home";
  home->isDir = true;
  home->parent = root;
  root->children = {home};

  auto *file = new TreeNode();
  file->name = "test.txt";
  file->isDir = false;
  file->parent = home;
  home->children = {file};

  bool ok = true;
  ok &= expectTrue(Utils::buildFullPath(root) == "/", "buildFullPath(root)");
  ok &=
      expectTrue(Utils::buildFullPath(home) == "/home", "buildFullPath(home)");
  ok &= expectTrue(Utils::buildFullPath(file) == "/home/test.txt",
                   "buildFullPath(file)");

  root->name = "C:/";
  ok &= expectTrue(Utils::buildFullPath(file) == "C:/home/test.txt",
                   "avoid duplicate separator after a drive root");
  root->name = "relative";
  ok &= expectTrue(Utils::localPath(file).isEmpty(),
                   "relative scan is display-only");
  root->name = ":/resource";
  ok &= expectTrue(Utils::localPath(file).isEmpty(),
                   "Qt resources are not local files");

  QTemporaryDir temp;
  root->name = temp.path();
  bool inFlatpak = false;
#ifdef Q_OS_LINUX
  inFlatpak = QFileInfo::exists(QStringLiteral("/.flatpak-info"));
#endif
  const QString expectedPath =
      inFlatpak ? QString() : temp.filePath("home/test.txt");
  ok &= expectTrue(temp.isValid() && Utils::localPath(file) == expectedPath,
                   "absolute native paths are display-only in Flatpak");
  home->name = "..";
  ok &= expectTrue(Utils::localPath(file).isEmpty(),
                   "reject non-name path components");
  home->name = "another/folder";
  ok &= expectTrue(Utils::localPath(file).isEmpty(),
                   "reject nested names with separators");

  const QDir fsRoot = QDir::root();
  ok &= expectTrue(!Utils::canDeleteLocalPath(QFileInfo(fsRoot.absolutePath())),
                   "a filesystem root cannot be deleted");
  ok &= expectTrue(!Utils::canDeleteLocalPath(QFileInfo(fsRoot.filePath("."))),
                   "a filesystem root alias cannot be deleted");
  ok &= expectTrue(Utils::canDeleteLocalPath(QFileInfo(temp.path())),
                   "a regular folder can be deleted");

  TreeModel::deleteSubtree(root);
  return ok;
}

} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);

  bool ok = true;
  ok &= testTreeLayout();
  ok &= testTreeReaderXml();
  ok &= testTreeReaderGzip();
  ok &= testGpscanXml11();
  ok &= testTreeReaderValidation();
  ok &= testFormatSize();
  ok &= testBuildFullPath();

  if (!ok) {
    std::cerr << "One or more tests failed.\n";
    return 1;
  }

  std::cout << "All tests passed.\n";
  return 0;
}
