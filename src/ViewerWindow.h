#pragma once

#include <QMainWindow>
#include <memory>

#include "TreeModel.h"

class CanvasWidget;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QProcess;
class QStackedWidget;
class QToolBar;

class ViewerWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit ViewerWindow(QWidget *parent = nullptr);
  ~ViewerWindow() override;
  bool openFilePath(const QString &path);

protected:
  void dragEnterEvent(QDragEnterEvent *event) override;
  void dropEvent(QDropEvent *event) override;

private slots:
  void openFile();
  void scanFolder();
  void reloadFile();
  void showAbout();
  void updateSelection(TreeNode *node);
  void changeColorMapping(int index);
  void deletePath(const QString &path);

private:
  void startFolderScan(const QString &folder);
  void showError(const QString &message);
  bool loadModelFromPath(const QString &path, const QString &failMessage,
                         const QString &scannedFolder = {});

  QStackedWidget *pages = nullptr;
  CanvasWidget *canvas = nullptr;
  QToolBar *toolBar = nullptr;
  QComboBox *colorMappingCombo = nullptr;
  QProcess *scanProcess = nullptr;
  QString currentPath;
  bool currentIsFolderScan = false;
};
