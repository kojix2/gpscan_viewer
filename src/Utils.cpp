#include "Utils.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace Utils {
namespace {

bool isAbsoluteNativePath(const QFileInfo &info) {
  if (!info.isNativePath() || !info.isAbsolute() ||
      info.filePath().contains(QChar::Null)) {
    return false;
  }
#ifdef Q_OS_WIN
  // A leading slash by itself is relative to the current drive on Windows.
  const QString path = QDir::fromNativeSeparators(info.filePath());
  return path.startsWith("//") ||
         (path.size() >= 3 && path[0].isLetter() && path.mid(1, 2) == ":/");
#else
  return true;
#endif
}

} // namespace

QString formatSize(quint64 bytes) {
  constexpr double KB = 1024.0;
  constexpr double MB = KB * 1024.0;
  constexpr double GB = MB * 1024.0;
  constexpr double TB = GB * 1024.0;

  if (bytes >= TB) {
    return QString::number(static_cast<double>(bytes) / TB, 'f', 2) + " TB";
  }
  if (bytes >= GB) {
    return QString::number(static_cast<double>(bytes) / GB, 'f', 2) + " GB";
  }
  if (bytes >= MB) {
    return QString::number(static_cast<double>(bytes) / MB, 'f', 2) + " MB";
  }
  if (bytes >= KB) {
    return QString::number(static_cast<double>(bytes) / KB, 'f', 2) + " KB";
  }
  return QString::number(bytes) + " B";
}

QString buildFullPath(const TreeNode *node) {
  if (!node) {
    return QString();
  }

  QStringList parts;
  const TreeNode *root = node;
  while (root->parent) {
    if (!root->name.isEmpty()) {
      parts.prepend(root->name);
    }
    root = root->parent;
  }

  if (root->name.isEmpty()) {
    return parts.join(u'/');
  }
  if (parts.isEmpty()) {
    return root->name;
  }

  QString path =
      root->posixRoot ? root->name : QDir::fromNativeSeparators(root->name);
  if (!path.endsWith(u'/')) {
    path += u'/';
  }
  return path + parts.join(u'/');
}

QString localPath(const TreeNode *node) {
  if (!node) {
    return {};
  }
#ifdef Q_OS_LINUX
  // A scan describes host paths, not the sandbox's filesystem.
  static const bool inFlatpak =
      QFileInfo::exists(QStringLiteral("/.flatpak-info"));
  if (inFlatpak) {
    return {};
  }
#endif
  const TreeNode *root = node;
  for (; root->parent; root = root->parent) {
    const QString &name = root->name;
    if (name.isEmpty() || name == "." || name == ".." || name.contains(u'/')) {
      return {};
    }
#ifdef Q_OS_WIN
    if (name.contains(u'\\') || name.contains(u':') || name.endsWith(u'.') ||
        name.endsWith(u' ')) {
      return {};
    }
#endif
  }
#ifdef Q_OS_WIN
  if (root->posixRoot) {
    return {};
  }
#endif

  const QString path = buildFullPath(node);
  return isAbsoluteNativePath(QFileInfo(path)) ? path : QString();
}

bool canDeleteLocalPath(const QFileInfo &info) {
  if (!isAbsoluteNativePath(info) || info.isRoot()) {
    return false;
  }
  if (info.isSymLink() || info.isFile()) {
    return true;
  }
  if (!info.isDir()) {
    return false;
  }
  const QString canonical = info.canonicalFilePath();
  return !canonical.isEmpty() && !QDir(canonical).isRoot();
}

} // namespace Utils
