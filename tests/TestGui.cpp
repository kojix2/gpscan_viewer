#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPalette>
#include <QPixmap>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QWindow>

#include <iostream>

#include "CanvasWidget.h"
#include "ViewerWindow.h"

namespace {

bool expect(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "[FAIL] " << message << '\n';
  }
  return condition;
}

void click(CanvasWidget &canvas, const QPointF &point,
           Qt::MouseButton button = Qt::LeftButton) {
  QMouseEvent event(QEvent::MouseButtonPress, point, point, button, button,
                    Qt::NoModifier);
  QApplication::sendEvent(&canvas, &event);
}

void moveMouse(CanvasWidget &canvas, const QPointF &point) {
  QMouseEvent event(QEvent::MouseMove, point, point, Qt::NoButton, Qt::NoButton,
                    Qt::NoModifier);
  QApplication::sendEvent(&canvas, &event);
}

TreeNode *addFile(TreeNode *parent, const QString &name, quint64 size) {
  auto *file = new TreeNode();
  file->name = name;
  file->size = size;
  file->parent = parent;
  parent->children.push_back(file);
  return file;
}

bool saveScreenshot(QWidget &widget, const QString &name) {
  const QString directory = qEnvironmentVariable("GPSCAN_TEST_SCREENSHOTS");
  return directory.isEmpty() ||
         expect(widget.grab().save(QDir(directory).filePath(name + ".png")),
                "save GUI screenshot");
}

bool testPixelSelection() {
  CanvasWidget canvas;
  canvas.resize(100, 40);
  canvas.show();

  auto model = std::make_shared<TreeModel>();
  auto *root = new TreeNode();
  root->isDir = true;
  model->setRoot(root);
  auto *large = addFile(root, "large.bin", 994);
  auto *thin = addFile(root, "<thin>.txt", 6);
  addFile(root, "empty.dat", 0);
  TreeNode *selection = nullptr;
  QObject::connect(&canvas, &CanvasWidget::selectedNodeChanged, &canvas,
                   [&](TreeNode *node) { selection = node; });

  canvas.setModel(model);
  QApplication::processEvents();
  const QImage beforeHover = canvas.grab().toImage();
  canvas.setColorMappingMode(CanvasWidget::ColorMappingMode::Level);
  const QImage levelColor = canvas.grab().toImage();
  bool ok =
      expect(levelColor != beforeHover, "changing the color mapping repaints");
  canvas.setPaletteName("Rainbow");
  ok &= expect(levelColor != canvas.grab().toImage(),
               "changing the palette repaints");
  canvas.setColorMappingMode(CanvasWidget::ColorMappingMode::Extension);
  canvas.setPaletteName({});
  const QImage beforeTooltip = canvas.grab().toImage();
  const QPoint hoverPos(99, 20);
  moveMouse(canvas, hoverPos);
  ok &= expect(selection == thin, "hover selects the rendered one-pixel file");
  ok &= expect(beforeTooltip != canvas.grab().toImage(),
               "hover adds a highlight");
  QHelpEvent tooltip(QEvent::ToolTip, hoverPos, canvas.mapToGlobal(hoverPos));
  QApplication::sendEvent(&canvas, &tooltip);
  ok &= expect(QToolTip::text().contains("&lt;thin&gt;"),
               "show filenames as literal tooltip text");
  QEvent leave(QEvent::Leave);
  QApplication::sendEvent(&canvas, &leave);
  ok &= expect(selection == nullptr && beforeTooltip == canvas.grab().toImage(),
               "leaving clears an unlocked selection and its outline");

  click(canvas, hoverPos);
  ok &= expect(selection == thin, "click locks the one-pixel file");
  ok &= saveScreenshot(canvas, "single-pixel-selection");
  const QImage locked = canvas.grab().toImage();
  const QPoint adjacent(98, 20);
  moveMouse(canvas, adjacent);
  QHelpEvent otherTip(QEvent::ToolTip, adjacent, canvas.mapToGlobal(adjacent));
  QApplication::sendEvent(&canvas, &otherTip);
  QApplication::sendEvent(&canvas, &leave);
  ok &= expect(selection == thin && locked == canvas.grab().toImage(),
               "motion, tooltips and leaving do not change a locked outline");
  click(canvas, adjacent, Qt::MiddleButton);
  ok &= expect(selection == thin, "middle-click does not unlock selection");
  click(canvas, adjacent);
  ok &= expect(selection == large, "unlock selects the tile under the click");
  moveMouse(canvas, hoverPos);
  ok &= expect(selection == thin, "unlock restores mouse tracking");

  click(canvas, adjacent);
  canvas.resize(40, 100);
  QApplication::processEvents();
  ok &= expect(selection == large, "resizing preserves a locked selection");
  click(canvas, QPointF(20, 0));
  ok &= expect(selection == thin,
               "topmost pixel selects the top tile after resize");
  moveMouse(canvas, QPointF(20, 1));
  ok &= expect(selection == large, "next row selects the adjacent tile");

  click(canvas, QPointF(20, 1));
  canvas.setModel(nullptr);
  ok &= expect(selection == nullptr, "replacing the model clears selection");
  canvas.setModel(model);
  moveMouse(canvas, QPointF(20, 0));
  ok &= expect(selection == thin, "replacing the model clears the lock");
  return ok;
}

bool testSelectionOutline() {
  CanvasWidget canvas;
  canvas.resize(120, 80);
  QPalette uiPalette = canvas.palette();
  uiPalette.setColor(QPalette::Highlight, Qt::blue);
  canvas.setPalette(uiPalette);
  canvas.show();

  auto model = std::make_shared<TreeModel>();
  auto *root = new TreeNode();
  root->isDir = true;
  model->setRoot(root);
  addFile(root, "outside.bin", 100);
  auto *folder = addFile(root, "folder", 100);
  folder->isDir = true;
  addFile(folder, "inside.txt", 40);
  addFile(folder, "another.log", 60);
  canvas.setModel(model);
  QApplication::processEvents();

  const QPoint inside(30, 20);
  const QPoint endpoint(59, 20);
  const QPoint ancestor(60, 20);
  const QPoint innerEdge(57, 20);
  const auto render = [&] {
    QImage frame(canvas.size(), QImage::Format_RGB32);
    canvas.render(&frame);
    return frame;
  };
  const QImage idle = render();
  moveMouse(canvas, inside);
  const QImage hovered = render();
  const QColor outline = hovered.pixelColor(endpoint);
  bool ok = expect(outline.red() >= 190 && outline.green() >= 190 &&
                       outline.blue() == 255 &&
                       outline != idle.pixelColor(endpoint),
                   "hovered tile uses a pale tint of the system accent");
  ok &= expect(hovered.pixelColor(ancestor) != idle.pixelColor(ancestor) &&
                   hovered.pixelColor(ancestor) != outline,
               "parent folder has a separate, more muted outline");
  click(canvas, inside);
  const QImage locked = render();
  ok &= expect(locked.pixelColor(innerEdge) == outline &&
                   hovered.pixelColor(innerEdge) == idle.pixelColor(innerEdge),
               "locking thickens the outline without changing its color");
  return ok;
}

bool testDeepTree() {
  CanvasWidget canvas;
  canvas.resize(120, 80);
  canvas.show();

  auto model = std::make_shared<TreeModel>();
  auto *root = new TreeNode();
  root->isDir = true;
  model->setRoot(root);
  TreeNode *folder = root;
  for (int i = 0; i < 20000; ++i) {
    folder = addFile(folder, "dir", 0);
    folder->isDir = true;
  }
  auto *leaf = addFile(folder, "leaf.txt", 42);
  if (!expect(model->computeDerivedSizes(), "compute sizes for a deep scan")) {
    return false;
  }

  TreeNode *selection = nullptr;
  QObject::connect(&canvas, &CanvasWidget::selectedNodeChanged, &canvas,
                   [&](TreeNode *node) { selection = node; });
  canvas.setColorMappingMode(CanvasWidget::ColorMappingMode::TopFolder);
  canvas.setModel(model);
  const QImage bitmap = canvas.grab().toImage();
  click(canvas, QPointF(60, 40));
  return expect(!bitmap.isNull(), "draw a deep scan") &&
         expect(selection == leaf, "select the leaf of a deep scan");
}

bool writeFile(const QString &path, const QByteArray &data) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

bool testViewerWindow() {
  QTemporaryDir dir;
  if (!expect(dir.isValid(), "create isolated GUI test directory")) {
    return false;
  }
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
  ViewerWindow window;
  window.resize(640, 420);
  window.show();
  QApplication::processEvents();
  auto *canvas = window.findChild<CanvasWidget *>();
  bool hasDropHint = false;
  for (const auto *label : window.findChildren<QLabel *>()) {
    if (label->isVisible() && label->text().contains(".gpscan")) {
      hasDropHint = true;
    }
  }
  bool ok = expect(canvas && !canvas->isVisible() && hasDropHint,
                   "show file drop instructions at startup");
  if (!canvas) {
    return false;
  }
  ok &= saveScreenshot(window, "startup");

  const QString scan = dir.filePath(QStringLiteral("Linux scan \u65E5.XML"));
  const QByteArray header =
      "<GrandPerspectiveScanDump><ScanInfo><Folder name=\"scan\">";
  const QByteArray trailer = "</Folder></ScanInfo></GrandPerspectiveScanDump>";
  if (!expect(writeFile(scan, header + "<File name=\"old.txt\" size=\"42\"/>" +
                                  trailer),
              "create a scan to drop")) {
    return false;
  }
  const QPoint dropPosition = window.centralWidget()->geometry().center();
  QMimeData mime;
  mime.setUrls({QUrl("https://example.com/scan.xml")});
  QDragEnterEvent remoteDrag(dropPosition, Qt::CopyAction, &mime,
                             Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(window.windowHandle(), &remoteDrag);
  ok &= expect(!remoteDrag.isAccepted(), "reject a remote scan URL");
  QDragLeaveEvent leave;
  QApplication::sendEvent(window.windowHandle(), &leave);

  mime.setUrls({QUrl::fromLocalFile(scan)});
  const auto actions = Qt::CopyAction | Qt::MoveAction;
  QDragEnterEvent localDrag(dropPosition, actions, &mime, Qt::LeftButton,
                            Qt::NoModifier);
  QApplication::sendEvent(window.windowHandle(), &localDrag);
  ok &= expect(localDrag.isAccepted(), "accept a local scan file drag");
  QDropEvent drop(dropPosition, actions, &mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(window.windowHandle(), &drop);
  QApplication::processEvents();
  ok &= expect(drop.isAccepted() && drop.dropAction() == Qt::CopyAction &&
                   canvas->isVisible() && QFile::exists(scan),
               "open a dropped scan without moving it");
  moveMouse(*canvas, canvas->rect().center());
  ok &= expect(window.statusBar()->currentMessage() == "scan/old.txt | 42 B",
               "show hovered path and size in the status bar");
  click(*canvas, canvas->rect().center());
  ok &= saveScreenshot(window, "selected-scan");

  ok &= expect(writeFile(scan, "<bad>"), "write a malformed scan to reload");
  QTimer timer;
  timer.setSingleShot(true);
  const auto errorObserver =
      QObject::connect(&timer, &QTimer::timeout, &window, [&] {
        auto *box =
            qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        ok &= expect(box && box->textFormat() == Qt::PlainText,
                     "display a plain-text error");
        if (box) {
          ok &= saveScreenshot(*box, "reload-error");
          box->button(QMessageBox::Ok)->click();
        }
      });
  timer.start(0);
  QMetaObject::invokeMethod(&window, "reloadFile");
  timer.stop();
  QObject::disconnect(errorObserver);
  ok &= expect(window.statusBar()->currentMessage() == "scan/old.txt | 42 B",
               "failed reload preserves the previous selection");
  ok &= expect(writeFile(scan, header + "<File name=\"new.txt\" size=\"99\"/>" +
                                   trailer),
               "write a valid replacement scan");
  QMetaObject::invokeMethod(&window, "reloadFile");
  click(*canvas, canvas->rect().center());
  ok &= expect(window.statusBar()->currentMessage() == "scan/new.txt | 99 B",
               "successful reload replaces the scan and selection");
  const QByteArray tally =
      "<GrandPerspectiveScanDump><ScanInfo fileSizeMeasure=\"tally\">"
      "<Folder name=\"scan\"><File name=\"counted.txt\" size=\"1\"/>";
  ok &= expect(writeFile(scan, tally + trailer), "write a tally scan");
  QMetaObject::invokeMethod(&window, "reloadFile");
  const QPoint center = canvas->rect().center();
  click(*canvas, center);
  ok &= expect(window.statusBar()->currentMessage() ==
                   "scan/counted.txt | 1 file",
               "tally status bar shows a count, not a byte size");
  ok &= saveScreenshot(window, "tally-selection");
  QHelpEvent tooltip(QEvent::ToolTip, center, canvas->mapToGlobal(center));
  QApplication::sendEvent(canvas, &tooltip);
  ok &= expect(QToolTip::text().contains("1 file"),
               "tally tooltip shows a count, not a byte size");

  const QString disposable = dir.filePath("delete-me.txt");
  ok &= expect(writeFile(disposable, "fixture"), "create a disposable file");
  for (auto response : {QMessageBox::Cancel, QMessageBox::Yes}) {
    const auto observer =
        QObject::connect(&timer, &QTimer::timeout, &window, [&] {
          auto *box =
              qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          ok &= expect(box && box->defaultButton() ==
                                  box->button(QMessageBox::Cancel),
                       "deletion defaults to Cancel");
          if (box) {
            box->button(response)->click();
          }
        });
    timer.start(0);
    QMetaObject::invokeMethod(&window, "deletePath",
                              Q_ARG(QString, disposable));
    timer.stop();
    QObject::disconnect(observer);
    ok &= expect(QFile::exists(disposable) == (response == QMessageBox::Cancel),
                 "delete the disposable file only when confirmed");
  }
  return ok;
}

bool testFolderScan(const QString &scannerDir) {
  QTemporaryDir dir;
  const QString folder = dir.filePath(QStringLiteral("-scan \u65E5 & data"));
  if (!expect(dir.isValid() && QDir().mkpath(folder) &&
                  writeFile(QDir(folder).filePath("first.txt"), "fixture"),
              "create a folder to scan")) {
    return false;
  }

  qputenv("PATH", QFile::encodeName(scannerDir + QDir::listSeparator()) +
                      qgetenv("PATH"));
  ViewerWindow window;
  window.resize(640, 420);
  window.show();
  auto *canvas = window.findChild<CanvasWidget *>();
  QAction *scanAction = nullptr;
  for (auto *action : window.menuBar()->findChildren<QAction *>()) {
    if (action->text() == "Scan &Folder...") {
      scanAction = action;
      break;
    }
  }
  if (!expect(canvas && scanAction, "offer Scan Folder in the menu")) {
    return false;
  }

  bool ok = true;
  QTimer::singleShot(0, &window, [&] {
    auto *picker =
        qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
    ok &= expect(picker && picker->fileMode() == QFileDialog::Directory,
                 "open a folder picker from the menu");
    if (picker) {
      picker->setDirectory(folder);
      QMetaObject::invokeMethod(picker, "accept");
    }
  });
  scanAction->trigger();

  auto waitForResult = [&](const QString &status,
                           QMessageBox::Icon expectedIcon = QMessageBox::NoIcon,
                           const QString &expectedDetail = {}) {
    QEventLoop loop;
    QTimer poll;
    bool sawExpectedDialog = false;
    bool sawDialog = false;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
      if (auto *box =
              qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
        sawDialog = true;
        sawExpectedDialog = box->icon() == expectedIcon &&
                            box->textFormat() == Qt::PlainText &&
                            box->text().contains(folder) &&
                            box->detailedText().contains(expectedDetail);
        box->accept();
      }
      if (sawDialog || (expectedIcon == QMessageBox::NoIcon &&
                        window.statusBar()->currentMessage() == status)) {
        loop.quit();
      }
    });
    poll.start(10);
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return expectedIcon == QMessageBox::NoIcon
               ? !sawDialog && window.statusBar()->currentMessage() == status
               : sawExpectedDialog;
  };

  const QString scanned = QStringLiteral("Scanned: %1").arg(folder);
  ok &= expect(waitForResult(scanned) && canvas->isVisible(),
               "display the result from gpscan");
  const QPoint center = canvas->rect().center();
  moveMouse(*canvas, center);
  ok &= expect(window.statusBar()->currentMessage().contains("/first.txt | "),
               "show the name of the scanned file");

#ifdef Q_OS_UNIX
  const QString unreadable = QDir(folder).filePath("unreadable");
  if (!expect(QDir().mkdir(unreadable) && QFile::setPermissions(unreadable, {}),
              "create a folder without read permission")) {
    return false;
  }
  if (!QFileInfo(unreadable).isReadable()) {
    QMetaObject::invokeMethod(&window, "reloadFile");
    ok &= expect(waitForResult(scanned, QMessageBox::Warning, "unreadable") &&
                     window.statusBar()->currentMessage() == scanned,
                 "warn about skipped entries and show the partial result");
  }
  const auto ownerAccess = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
  ok &= expect(QFile::setPermissions(unreadable, ownerAccess) &&
                   QDir().rmdir(unreadable),
               "remove the unreadable test folder");
#endif

  QMetaObject::invokeMethod(&window, "reloadFile");
  auto *progress =
      qobject_cast<QProgressDialog *>(QApplication::activeModalWidget());
  auto *cancel = progress ? progress->findChild<QPushButton *>() : nullptr;
  if (!expect(cancel, "offer cancellation while scanning")) {
    return false;
  }
  cancel->click();
  ok &= expect(waitForResult("Scan canceled") && canvas->isVisible(),
               "keep displaying the scan when a rescan is canceled");

  ok &= expect(QFile::rename(QDir(folder).filePath("first.txt"),
                             QDir(folder).filePath("second.txt")),
               "rename the scanned file");
  QMetaObject::invokeMethod(&window, "reloadFile");
  ok &= expect(waitForResult(scanned), "reload by scanning the folder again");
  moveMouse(*canvas, center);
  const QString selection = window.statusBar()->currentMessage();
  ok &= expect(selection.contains("/second.txt | "),
               "display the updated folder contents");

  ok &= expect(QDir(folder).removeRecursively(), "remove the test folder");
  QMetaObject::invokeMethod(&window, "reloadFile");
  ok &=
      expect(waitForResult({}, QMessageBox::Critical) &&
                 window.statusBar()->currentMessage() == selection,
             "report a scanner failure and keep displaying the last good scan");
  return ok;
}

} // namespace

int main(int argc, char **argv) {
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc, argv);
  bool ok = testPixelSelection();
  ok &= testSelectionOutline();
  ok &= testDeepTree();
  ok &= testViewerWindow();
  const QString scannerDir = app.arguments().value(1);
  if (!scannerDir.isEmpty()) {
    ok &= testFolderScan(scannerDir);
  }
  return ok ? 0 : 1;
}
