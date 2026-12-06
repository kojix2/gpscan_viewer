#include "TreeModel.h"

#include <limits>

TreeModel::~TreeModel() { deleteSubtree(rootNode); }

void TreeModel::deleteSubtree(TreeNode *node) {
  if (!node) {
    return;
  }

  QVector<TreeNode *> pending{node};
  while (!pending.isEmpty()) {
    TreeNode *current = pending.takeLast();
    pending += current->children;
    delete current;
  }
}

bool TreeModel::computeDerivedSizes() {
  if (!rootNode) {
    return true;
  }

  struct Frame {
    TreeNode *node;
    qsizetype nextChild = 0;
    quint64 total = 0;
  };
  QVector<Frame> stack{{rootNode}};
  while (!stack.isEmpty()) {
    Frame &frame = stack.last();
    if (frame.nextChild < frame.node->children.size()) {
      TreeNode *child = frame.node->children[frame.nextChild++];
      stack.push_back({child});
      continue;
    }

    if (frame.node->size == 0) {
      frame.node->size = frame.total;
    }
    const quint64 size = frame.node->size;
    stack.removeLast();
    if (!stack.isEmpty()) {
      quint64 &total = stack.last().total;
      if (size > std::numeric_limits<quint64>::max() - total) {
        return false;
      }
      total += size;
    }
  }
  return true;
}
