#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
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
  QHelpEvent tooltip(QEvent::ToolTip, hoverPos, canvas.mapToGlobal(hoverPos));
  QApplication::sendEvent(&canvas, &tooltip);
  ok &= expect(QToolTip::text().contains("&lt;thin&gt;"),
               "show filenames as literal tooltip text");
  ok &= expect(beforeTooltip != canvas.grab().toImage(),
               "hover adds a highlight");
  QEvent leave(QEvent::Leave);
  QApplication::sendEvent(&canvas, &leave);
  ok &= expect(beforeTooltip == canvas.grab().toImage(),
               "hover outline disappears when the cursor leaves");

  click(canvas, QPointF(99, 20));
  ok &= expect(selection == thin, "select a rendered one-pixel file");
  ok &= saveScreenshot(canvas, "single-pixel-selection");
  click(canvas, QPointF(98, 20));
  ok &= expect(selection == large, "select the tile left of the rounded edge");
  click(canvas, QPointF(99, 20), Qt::MiddleButton);
  ok &= expect(selection == large, "middle-click does not change selection");

  canvas.resize(40, 100);
  QApplication::processEvents();
  click(canvas, QPointF(20, 0));
  ok &= expect(selection == thin,
               "topmost pixel selects the top tile after resize");
  click(canvas, QPointF(20, 1));
  ok &= expect(selection == large, "next row selects the adjacent tile");

  canvas.setModel(nullptr);
  ok &= expect(selection == nullptr, "replacing the model clears selection");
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
  click(*canvas, canvas->rect().center());
  ok &= expect(window.statusBar()->currentMessage() == "scan/old.txt | 42 B",
               "show selected path and size in the status bar");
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

} // namespace

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  bool ok = testPixelSelection();
  ok &= testDeepTree();
  ok &= testViewerWindow();
  return ok ? 0 : 1;
}
