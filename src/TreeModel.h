#pragma once

#include <QRectF>
#include <QString>
#include <QVector>

struct TreeNode {
  QString name;
  quint64 size = 0;
  bool isDir = false;
  bool posixRoot = false; // The scan root uses POSIX path syntax.

  TreeNode *parent = nullptr;
  QVector<TreeNode *> children;
  QRectF rect;
};

class TreeModel {
public:
  enum class SizeMeasure { Bytes, FileCount };

  TreeModel() = default;
  ~TreeModel();
  TreeModel(const TreeModel &) = delete;
  TreeModel &operator=(const TreeModel &) = delete;

  TreeNode *root() const { return rootNode; }
  void setRoot(TreeNode *node) { rootNode = node; }

  bool computeDerivedSizes();
  SizeMeasure sizeMeasure() const { return measure; }
  void setSizeMeasure(SizeMeasure value) { measure = value; }

  static void deleteSubtree(TreeNode *node);

private:
  TreeNode *rootNode = nullptr;
  SizeMeasure measure = SizeMeasure::Bytes;
};
