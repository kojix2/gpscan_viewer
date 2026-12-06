#pragma once

#include <QString>

#include "TreeModel.h"

class QFileInfo;

namespace Utils {

// Convert bytes to a human-readable format (e.g., 1024 -> "1.0 KB")
QString formatSize(quint64 bytes);

// Build the full path for a node
QString buildFullPath(const TreeNode *node);

// Return an absolute native path, or an empty string for display-only entries.
QString localPath(const TreeNode *node);
bool canDeleteLocalPath(const QFileInfo &info);

} // namespace Utils
