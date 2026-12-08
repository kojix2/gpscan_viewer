#include "CanvasWidget.h"

#include <QClipboard>
#include <QContextMenuEvent>
#include <QHash>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QToolTip>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cmath>

#include "TreeLayout.h"
#include "Utils.h"
#include "Palette.h"

namespace {

constexpr int kGradientSteps = 256;

std::array<QRgb, kGradientSteps> buildGradientColors(const QColor &base,
                                                     double colorGradient) {
  std::array<QRgb, kGradientSteps> colors{};

  float hue = 0.0f;
  float saturation = 0.0f;
  float brightness = 0.0f;
  float alpha = 1.0f;
  QColor hsv = base.toHsv();
  hsv.getHsvF(&hue, &saturation, &brightness, &alpha);
  if (hue < 0.0f) {
    hue = 0.0f;
  }

  auto clamp01 = [](double v) { return std::clamp(v, 0.0, 1.0); };

  // Darker colors (0..127)
  for (int j = 0; j < 128; ++j) {
    double adjust = colorGradient * (128.0 - static_cast<double>(j)) / 128.0;
    double b = clamp01(static_cast<double>(brightness) * (1.0 - adjust));
    QColor mod = QColor::fromHsvF(hue, clamp01(saturation), b, clamp01(alpha));
    colors[j] = mod.rgb();
  }

  // Lighter colors (128..255)
  for (int j = 0; j < 128; ++j) {
    double adjust = colorGradient * static_cast<double>(j) / 128.0;
    double dif = 1.0 - static_cast<double>(brightness);
    double absAdjust = (dif + saturation) * adjust;
    double b = brightness;
    double s = saturation;

    if (absAdjust < dif) {
      b = clamp01(static_cast<double>(brightness) + absAdjust);
    } else {
      s = clamp01(saturation + dif - absAdjust);
      b = 1.0;
    }

    QColor mod = QColor::fromHsvF(hue, clamp01(s), clamp01(b), clamp01(alpha));
    colors[128 + j] = mod.rgb();
  }

  return colors;
}

} // namespace

CanvasWidget::CanvasWidget(QWidget *parent) : QWidget(parent) {
  setMouseTracking(true);
  setFocusPolicy(Qt::ClickFocus);
  currentPaletteName = palettes::defaultPaletteName();
  tilePalette = palettes::paletteForName(currentPaletteName);
}

void CanvasWidget::setPaletteName(const QString &name) {
  const QString effective = palettes::canonicalNameOrDefault(name);
  if (currentPaletteName == effective) {
    return;
  }

  QVector<QColor> next = palettes::paletteForName(effective);
  if (next.isEmpty()) {
    return;
  }

  currentPaletteName = effective;
  tilePalette = std::move(next);
  invalidateTreemap();
}

QString CanvasWidget::paletteName() const { return currentPaletteName; }

QString CanvasWidget::displaySize(const TreeNode *node) const {
  if (model && model->sizeMeasure() == TreeModel::SizeMeasure::FileCount) {
    return node->size == 1 ? tr("1 file") : tr("%1 files").arg(node->size);
  }
  return Utils::formatSize(node->size);
}

void CanvasWidget::setColorMappingMode(ColorMappingMode mode) {
  if (colorMappingMode != mode) {
    colorMappingMode = mode;
    invalidateTreemap();
  }
}

void CanvasWidget::setModel(std::shared_ptr<TreeModel> newModel) {
  setSelection(nullptr);
  model = std::move(newModel);
  relayout();
}

void CanvasWidget::paintEvent(QPaintEvent *event) {
  Q_UNUSED(event);
  QPainter painter(this);
  if (treemap.isNull() && model && model->root()) {
    renderTreemap();
  }
  if (treemap.isNull()) {
    painter.fillRect(rect(), Qt::black);
    return;
  }
  painter.drawImage(0, 0, treemap);

  if (selectedNode) {
    drawSelection(painter);
  }
}

void CanvasWidget::setSelection(TreeNode *node, bool locked) {
  locked = node && locked;
  const bool nodeChanged = node != selectedNode;
  if (!nodeChanged && selectionLocked == locked) {
    return;
  }

  selectedNode = node;
  selectionLocked = locked;
  QToolTip::hideText();
  if (nodeChanged) {
    emit selectedNodeChanged(node);
  }
  update();
}

void CanvasWidget::mousePressEvent(QMouseEvent *event) {
  if (event->button() != Qt::LeftButton) {
    QWidget::mousePressEvent(event);
    return;
  }

  const auto pos = event->position();
  auto *node = findNode(QPoint(std::floor(pos.x()), std::floor(pos.y())));
  setSelection(node, !selectionLocked);
}

void CanvasWidget::relayout() {
  if (model && model->root()) {
    TreeLayout::layout(model->root(), QRectF(rect()));
  }
  invalidateTreemap();
}

void CanvasWidget::resizeEvent(QResizeEvent *event) {
  QWidget::resizeEvent(event);
  if (!selectionLocked) {
    setSelection(nullptr);
  }
  relayout();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent *event) {
  if (!selectionLocked) {
    const auto pos = event->position();
    setSelection(findNode(QPoint(std::floor(pos.x()), std::floor(pos.y()))));
  }
}

bool CanvasWidget::event(QEvent *event) {
  if (event->type() == QEvent::Leave) {
    if (!selectionLocked) {
      setSelection(nullptr);
    }
  } else if (event->type() == QEvent::ToolTip) {
    const auto *helpEvent = static_cast<QHelpEvent *>(event);
    auto *node = findNode(helpEvent->pos());
    if (!selectionLocked) {
      setSelection(node);
    }
    if (node && node == selectedNode) {
      // Explicit markup with escaped text keeps literal filenames literal.
      const QString tip =
          QStringLiteral("<div style='white-space: pre'>%1<br>%2</div>")
              .arg(Utils::buildFullPath(node).toHtmlEscaped(),
                   displaySize(node));
      QToolTip::showText(helpEvent->globalPos(), tip, this,
                         pixelRect(node->rect));
    } else {
      QToolTip::hideText();
      event->ignore();
    }
    return true;
  }
  return QWidget::event(event);
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent *event) {
  const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
  TreeNode *hit = keyboard ? selectedNode : findNode(event->pos());
  if (!hit) {
    event->ignore();
    return;
  }

  setSelection(hit, true);
  const QPoint globalPos = keyboard ? mapToGlobal(pixelRect(hit->rect).center())
                                    : event->globalPos();
  showContextMenu(globalPos, hit);
}

void CanvasWidget::showContextMenu(const QPoint &globalPos, TreeNode *node) {
  if (!node) {
    return;
  }

  const QString fullPath = Utils::buildFullPath(node);
  if (fullPath.isEmpty()) {
    return;
  }

  const QString localPath = Utils::localPath(node);
  const QFileInfo info(localPath);
  QString revealPath;
  if (!localPath.isEmpty()) {
    revealPath = info.isDir() ? localPath : info.absolutePath();
  }

  QMenu menu(this);

  QAction *openAction = menu.addAction(tr("Open"));
  QAction *revealAction = menu.addAction(tr("Reveal"));
  QAction *copyPathAction = menu.addAction(tr("Copy Path"));
  QAction *deleteAction = menu.addAction(tr("Delete"));

  openAction->setEnabled(!localPath.isEmpty() && info.exists());
  revealAction->setEnabled(!revealPath.isEmpty() &&
                           QFileInfo(revealPath).isDir());
  deleteAction->setEnabled(Utils::canDeleteLocalPath(info));

  connect(openAction, &QAction::triggered, this, [localPath]() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(localPath));
  });
  connect(revealAction, &QAction::triggered, this, [revealPath]() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(revealPath));
  });
  connect(copyPathAction, &QAction::triggered, this, [fullPath]() {
    if (auto *clipboard = QGuiApplication::clipboard()) {
      clipboard->setText(fullPath);
    }
  });
  connect(deleteAction, &QAction::triggered, this,
          [this, localPath]() { emit requestDeletePath(localPath); });

  menu.exec(globalPos);
}

QRect CanvasWidget::pixelRect(const QRectF &rect) const {
  const int left = qRound(rect.left());
  const int right = qRound(rect.right());
  const int top = qRound(rect.bottom());
  const int bottom = qRound(rect.top());
  return QRect(left, height() - top, right - left, top - bottom);
}

void CanvasWidget::invalidateTreemap() {
  treemap = {};
  update();
}

void CanvasWidget::drawBevelRect(QImage &image, const QRectF &rect,
                                 const QRect &pixels,
                                 const Gradient &gradientColors) {
  const int x0 = pixels.x();
  const int y0 = image.height() - pixels.y() - pixels.height();
  const int rectWidth = pixels.width();
  const int rectHeight = pixels.height();

  const int imgWidth = image.width();
  const int imgHeight = image.height();

  auto *imagePixels = reinterpret_cast<QRgb *>(image.bits());
  const int stride = image.bytesPerLine() / static_cast<int>(sizeof(QRgb));

  auto setPixel = [&](int x, int y, QRgb color) {
    if (x < 0 || x >= imgWidth || y < 0 || y >= imgHeight) {
      return;
    }
    imagePixels[qsizetype(y) * stride + x] = color;
  };

  // Horizontal lines: upper-left triangle
  for (int y = 0; y < rectHeight; ++y) {
    double gradient = 256.0 * (y0 + y + 0.5 - rect.y()) / rect.height();
    int gradientIndex =
        std::clamp(static_cast<int>(std::lround(gradient)), 0, 255);
    QRgb color = gradientColors[gradientIndex];

    int maxX = qint64(rectHeight - y - 1) * rectWidth / rectHeight;
    int yWrite =
        imgHeight - y0 - y - 1; // Match original bitmap's flipped Y-axis
    for (int x = 0; x < maxX; ++x) {
      setPixel(x0 + x, yWrite, color);
    }
  }

  // Vertical lines: lower-right triangle
  for (int x = 0; x < rectWidth; ++x) {
    double gradient = 256.0 * (1.0 - (x0 + x + 0.5 - rect.x()) / rect.width());
    int gradientIndex =
        std::clamp(static_cast<int>(std::lround(gradient)), 0, 255);
    QRgb color = gradientColors[gradientIndex];

    int minY = qint64(rectWidth - x - 1) * rectHeight / rectWidth;
    int startY = imgHeight - y0 - rectHeight;
    int rows = rectHeight - minY;
    for (int y = 0; y < rows; ++y) {
      setPixel(x0 + x, startY + y, color);
    }
  }
}

void CanvasWidget::renderTreemap() {
  treemap = QImage(size(), QImage::Format_RGB32);
  if (treemap.isNull()) {
    return;
  }
  treemap.fill(Qt::black);

  struct Tile {
    const TreeNode *node;
    const TreeNode *topFolder;
    int depth;
  };
  const TreeNode *root = model->root();
  QVector<Tile> pending{{root, root, 0}};
  QHash<QRgb, Gradient> gradients;
  while (!pending.isEmpty()) {
    const Tile tile = pending.takeLast();
    const QRect pixels = pixelRect(tile.node->rect);
    if (pixels.isEmpty()) {
      continue;
    }

    bool covered = false;
    const auto &children = tile.node->children;
    for (auto child = children.crbegin(); child != children.crend(); ++child) {
      const QRect childPixels = pixelRect((*child)->rect);
      if (!childPixels.isEmpty()) {
        const TreeNode *topFolder =
            tile.depth == 0 && (*child)->isDir ? *child : tile.topFolder;
        pending.push_back({*child, topFolder, tile.depth + 1});
        covered |= childPixels == pixels;
      }
    }
    if (covered) {
      continue;
    }

    const QColor base = colorForNode(tile.node, tile.depth, tile.topFolder);
    auto gradient = gradients.constFind(base.rgb());
    if (gradient == gradients.constEnd()) {
      gradient = gradients.insert(base.rgb(), buildGradientColors(base, 0.5));
    }
    drawBevelRect(treemap, tile.node->rect, pixels, *gradient);
  }
}

void CanvasWidget::drawSelection(QPainter &painter) {
  const QRect pixels = pixelRect(selectedNode->rect);
  if (pixels.isEmpty()) {
    return;
  }
  painter.setBrush(Qt::NoBrush);

  QColor accent = palette().color(QPalette::Highlight).toRgb();
  const QColor endpoint =
      QColor::fromRgbF((3 + accent.redF()) / 4, (3 + accent.greenF()) / 4,
                       (3 + accent.blueF()) / 4);
  accent.setAlphaF(0.6f);
  painter.setPen(QPen(accent, 1));
  QRect previous = pixels;
  for (auto *parent = selectedNode->parent; parent; parent = parent->parent) {
    const QRect bounds = pixelRect(parent->rect);
    if (bounds == rect()) {
      break; // No folder outline around the entire view.
    }
    if (bounds != previous) {
      // Just outside the folder so its outline doesn't cover the selected tile.
      painter.drawRect(QRectF(bounds).adjusted(-0.5, -0.5, 0.5, 0.5));
      previous = bounds;
    }
  }

  if (!selectionLocked && pixels == rect()) {
    return;
  }
  const int width = selectionLocked ? 3 : 2;
  if (pixels.width() <= width || pixels.height() <= width) {
    painter.fillRect(pixels, endpoint);
    return;
  }
  const qreal inset = width / 2.0;
  painter.setPen(QPen(endpoint, width));
  painter.drawRect(QRectF(pixels).adjusted(inset, inset, -inset, -inset));
}

QColor CanvasWidget::colorForNode(const TreeNode *node, int depth,
                                  const TreeNode *topFolder) const {
  if (!node) {
    return QColor(128, 128, 128);
  }

  if (tilePalette.isEmpty()) {
    return QColor(128, 128, 128);
  }

  auto extensionKey = [](const QString &name) -> QString {
    int dot = name.lastIndexOf('.');
    if (dot <= 0 || dot == name.size() - 1) {
      return QString();
    }
    return name.mid(dot + 1).toLower();
  };

  auto folderKey = [](const TreeNode *n) -> QString {
    if (!n) {
      return QString();
    }
    if (n->isDir) {
      return n->name;
    }
    return n->parent ? n->parent->name : QString();
  };

  int index = 0;
  switch (colorMappingMode) {
  case ColorMappingMode::Extension: {
    // Matches GrandPerspective's "extension" mapping idea.
    QString key = node->isDir ? node->name : extensionKey(node->name);
    if (key.isEmpty()) {
      key = node->name;
    }
    index = static_cast<int>(qHash(key) % static_cast<uint>(tilePalette.size()));
    break;
  }
  case ColorMappingMode::Name: {
    index = static_cast<int>(qHash(node->name) %
                             static_cast<uint>(tilePalette.size()));
    break;
  }
  case ColorMappingMode::Folder: {
    QString key = folderKey(node);
    if (key.isEmpty()) {
      key = node->name;
    }
    index = static_cast<int>(qHash(key) % static_cast<uint>(tilePalette.size()));
    break;
  }
  case ColorMappingMode::TopFolder: {
    QString key = topFolder->name;
    if (key.isEmpty()) {
      key = node->name;
    }
    index = static_cast<int>(qHash(key) % static_cast<uint>(tilePalette.size()));
    break;
  }
  case ColorMappingMode::Level: {
    // Similar to GrandPerspective's level mapping: clamp to last color.
    index = std::min(depth, static_cast<int>(tilePalette.size()) - 1);
    break;
  }
  case ColorMappingMode::Nothing:
  default:
    index = 0;
    break;
  }

  return tilePalette[index];
}

TreeNode *CanvasWidget::findNode(const QPoint &pos) const {
  TreeNode *node = model ? model->root() : nullptr;
  if (!node || !pixelRect(node->rect).contains(pos)) {
    return nullptr;
  }

  while (true) {
    TreeNode *hit = nullptr;
    for (TreeNode *child : node->children) {
      if (pixelRect(child->rect).contains(pos)) {
        hit = child;
        break;
      }
    }
    if (!hit) {
      return node;
    }
    node = hit;
  }
}
