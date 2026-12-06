#include <QApplication>
#include <QDir>
#include <QMouseEvent>
#include <QPixmap>
#include <QToolTip>

#include <iostream>

#include "CanvasWidget.h"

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
  bool ok = expect(levelColor != beforeHover, "changing the color mapping repaints");
  canvas.setPaletteName("Rainbow");
  ok &= expect(levelColor != canvas.grab().toImage(), "changing the palette repaints");
  canvas.setColorMappingMode(CanvasWidget::ColorMappingMode::Extension);
  canvas.setPaletteName({});
  const QImage beforeTooltip = canvas.grab().toImage();
  const QPoint hoverPos(99, 20);
  QHelpEvent tooltip(QEvent::ToolTip, hoverPos, canvas.mapToGlobal(hoverPos));
  QApplication::sendEvent(&canvas, &tooltip);
  ok &= expect(QToolTip::text().contains("&lt;thin&gt;"),
               "show filenames as literal tooltip text");
  ok &= expect(beforeTooltip != canvas.grab().toImage(), "hover adds a highlight");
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
  ok &= expect(selection == thin, "topmost pixel selects the top tile after resize");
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

} // namespace

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  bool ok = testPixelSelection();
  ok &= testDeepTree();
  return ok ? 0 : 1;
}
