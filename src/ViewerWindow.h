#pragma once

#include <QMainWindow>
#include <memory>

#include "TreeModel.h"

class CanvasWidget;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QStackedWidget;
class QToolBar;

class ViewerWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit ViewerWindow(QWidget *parent = nullptr);
  bool openFilePath(const QString &path);

protected:
  void dragEnterEvent(QDragEnterEvent *event) override;
  void dropEvent(QDropEvent *event) override;

private slots:
  void openFile();
  void reloadFile();
  void showAbout();
  void updateSelection(TreeNode *node);
  void changeColorMapping(int index);
  void deletePath(const QString &path);

private:
  void setModel(std::shared_ptr<TreeModel> model, const QString &sourcePath);
  void showError(const QString &message);
  bool loadModelFromPath(const QString &path, const QString &failMessage);

  QStackedWidget *pages = nullptr;
  CanvasWidget *canvas = nullptr;
  QToolBar *toolBar = nullptr;
  QComboBox *colorMappingCombo = nullptr;
  QString currentPath;
};
