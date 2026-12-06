#pragma once

#include <QImage>
#include <QWidget>
#include <array>
#include <memory>

#include <QString>

#include "TreeModel.h"

class CanvasWidget : public QWidget {
  Q_OBJECT

public:
  enum class ColorMappingMode {
    Extension,
    Name,
    Folder,
    TopFolder,
    Level,
    Nothing,
  };

  explicit CanvasWidget(QWidget *parent = nullptr);

  void setModel(std::shared_ptr<TreeModel> model);
  void setColorMappingMode(ColorMappingMode mode);

  void setPaletteName(const QString &name);
  QString paletteName() const;
  QString displaySize(const TreeNode *node) const;

signals:
  void selectedNodeChanged(TreeNode *node);
  void requestDeletePath(const QString &path);

protected:
  void paintEvent(QPaintEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  bool event(QEvent *event) override;
  void contextMenuEvent(QContextMenuEvent *event) override;

private:
  using Gradient = std::array<QRgb, 256>;

  QColor colorForNode(const TreeNode *node, int depth,
                      const TreeNode *topFolder) const;

  // Draw rectangle with GrandPerspective-style two-triangle gradient
  void drawBevelRect(QImage &image, const QRectF &rect, const QRect &pixels,
                     const Gradient &gradientColors);

  void renderTreemap();
  void invalidateTreemap();
  void drawSelection(QPainter &painter, TreeNode *node);
  void drawHoveredAncestors(QPainter &painter, TreeNode *node);
  TreeNode *findNode(const QPoint &pos) const;
  void selectNode(TreeNode *node);
  void setHoveredNode(TreeNode *node);
  void relayout();
  void showContextMenu(const QPoint &globalPos, TreeNode *node);
  QRect pixelRect(const QRectF &rect) const;

  std::shared_ptr<TreeModel> model;
  QImage treemap;
  TreeNode *selectedNode = nullptr;
  TreeNode *hoveredNode = nullptr;
  QVector<QColor> palette;
  QString currentPaletteName;
  ColorMappingMode colorMappingMode = ColorMappingMode::Extension;
};
