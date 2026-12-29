#include "ViewerWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QProgressDialog>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QUrl>

#include "CanvasWidget.h"
#include "Palette.h"
#include "TreeReader.h"
#include "Utils.h"

namespace {

QString droppedScanPath(const QDropEvent &event) {
  const auto urls = event.mimeData()->urls();
  if (!event.possibleActions().testFlag(Qt::CopyAction) || urls.size() != 1 ||
      !urls.first().isLocalFile()) {
    return {};
  }

  const QFileInfo file(urls.first().toLocalFile());
  const QString suffix = file.suffix().toLower();
  if ((suffix == QStringLiteral("gpscan") || suffix == QStringLiteral("xml")) &&
      file.isFile()) {
    return file.absoluteFilePath();
  }
  return {};
}

QString scannerExecutable() {
#ifdef Q_OS_WIN
  const QString name = QStringLiteral("gpscan.exe");
#else
  const QString name = QStringLiteral("gpscan");
#endif
  const QString bundled = QStandardPaths::findExecutable(
      name, {QCoreApplication::applicationDirPath()});
  return bundled.isEmpty() ? QStandardPaths::findExecutable(name) : bundled;
}

} // namespace

ViewerWindow::ViewerWindow(QWidget *parent)
    : QMainWindow(parent), pages(new QStackedWidget(this)),
      canvas(new CanvasWidget(pages)) {
  setWindowTitle("gpscan_viewer");
  setAcceptDrops(true);
  setCentralWidget(pages);

  auto *dropHint = new QLabel(tr("Drop a .gpscan or .xml file here, or choose "
                                 "Scan Folder from the File menu."),
                              pages);
  dropHint->setAlignment(Qt::AlignCenter);
  dropHint->setWordWrap(true);
  pages->addWidget(dropHint);
  pages->addWidget(canvas);

  // Create toolbar
  toolBar = addToolBar(tr("Main Toolbar"));
  toolBar->setMovable(false);
  toolBar->setIconSize(QSize(24, 24));

  // Open action with icon
  QAction *openAction = new QAction(
      style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Open"), this);
  openAction->setShortcut(QKeySequence::Open);
  openAction->setToolTip(tr("Open scan data file"));
  toolBar->addAction(openAction);

  // Reload action with icon
  QAction *reloadAction = new QAction(
      style()->standardIcon(QStyle::SP_BrowserReload), tr("Reload"), this);
  reloadAction->setShortcut(QKeySequence::Refresh);
  reloadAction->setToolTip(tr("Reload the file or rescan the folder"));
  toolBar->addAction(reloadAction);

  toolBar->addSeparator();

  // Color mapping selector
  toolBar->addWidget(new QLabel(tr("Color by: "), this));
  colorMappingCombo = new QComboBox(this);
  colorMappingCombo->addItem(tr("Extension"));
  colorMappingCombo->addItem(tr("Name"));
  colorMappingCombo->addItem(tr("Folder"));
  colorMappingCombo->addItem(tr("Top Folder"));
  colorMappingCombo->addItem(tr("Level"));
  colorMappingCombo->addItem(tr("Nothing"));
  colorMappingCombo->setCurrentIndex(0); // Default: Extension
  colorMappingCombo->setToolTip(tr("Color mapping scheme"));
  toolBar->addWidget(colorMappingCombo);

  // Menus
  auto *fileMenu = menuBar()->addMenu(tr("&File"));
  fileMenu->addAction(openAction);
  QAction *scanAction = fileMenu->addAction(tr("Scan &Folder..."));
  fileMenu->addAction(reloadAction);
  fileMenu->addSeparator();
  QAction *quitAction = fileMenu->addAction(tr("&Quit"));
  quitAction->setShortcut(QKeySequence::Quit);

  auto *paletteMenu = menuBar()->addMenu(tr("&Palette"));
  auto *paletteGroup = new QActionGroup(this);
  paletteGroup->setExclusive(true);

  auto *settings = new QSettings("GrandPerspective", "gpscan_viewer", this);
  const QString initialPalette = palettes::canonicalNameOrDefault(
      settings->value("paletteName", palettes::defaultPaletteName())
          .toString());

  for (const QString &name : palettes::builtInPaletteNames()) {
    QAction *action = paletteMenu->addAction(name);
    action->setCheckable(true);
    action->setActionGroup(paletteGroup);
    action->setData(name);

    connect(action, &QAction::triggered, this, [this, action, settings]() {
      const QString chosen =
          palettes::canonicalNameOrDefault(action->data().toString());
      canvas->setPaletteName(chosen);
      settings->setValue("paletteName", canvas->paletteName());
    });

    if (name == initialPalette) {
      action->setChecked(true);
    }
  }

  auto *helpMenu = menuBar()->addMenu(tr("&Help"));
  QAction *aboutAction = helpMenu->addAction(tr("&About"));

  // Connections
  connect(openAction, &QAction::triggered, this, &ViewerWindow::openFile);
  connect(scanAction, &QAction::triggered, this, &ViewerWindow::scanFolder);
  connect(reloadAction, &QAction::triggered, this, &ViewerWindow::reloadFile);
  connect(quitAction, &QAction::triggered, this, &ViewerWindow::close);
  connect(aboutAction, &QAction::triggered, this, &ViewerWindow::showAbout);
  connect(canvas, &CanvasWidget::selectedNodeChanged, this,
          &ViewerWindow::updateSelection);
  connect(canvas, &CanvasWidget::requestDeletePath, this,
          &ViewerWindow::deletePath);
  connect(colorMappingCombo,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &ViewerWindow::changeColorMapping);

  canvas->setPaletteName(initialPalette);
}

ViewerWindow::~ViewerWindow() {
  if (scanProcess) {
    scanProcess->disconnect(this);
    scanProcess->kill();
    scanProcess->waitForFinished();
  }
}

void ViewerWindow::dragEnterEvent(QDragEnterEvent *event) {
  if (!droppedScanPath(*event).isEmpty()) {
    event->setDropAction(Qt::CopyAction);
    event->accept();
  }
}

void ViewerWindow::dropEvent(QDropEvent *event) {
  const QString path = droppedScanPath(*event);
  if (path.isEmpty()) {
    return;
  }

  event->setDropAction(Qt::CopyAction);
  event->accept();
  QTimer::singleShot(0, this, [this, path] { openFilePath(path); });
}

void ViewerWindow::openFile() {
  QString path = QFileDialog::getOpenFileName(
      this, tr("Open Scan Data"), QString(),
      tr("GrandPerspective Scan Data (*.gpscan *.xml);;All Files (*)"));
  if (path.isEmpty()) {
    return;
  }
  openFilePath(path);
}

bool ViewerWindow::openFilePath(const QString &path) {
  if (path.isEmpty()) {
    return false;
  }
  return loadModelFromPath(path, tr("Failed to load file."));
}

void ViewerWindow::scanFolder() {
  if (scanProcess) {
    return;
  }
  const QString folder = QFileDialog::getExistingDirectory(
      this, tr("Scan Folder"), currentIsFolderScan ? currentPath : QString());
  if (!folder.isEmpty()) {
    startFolderScan(folder);
  }
}

void ViewerWindow::startFolderScan(const QString &folder) {
  if (scanProcess) {
    return;
  }
  const QString program = scannerExecutable();
  if (program.isEmpty()) {
    showError(tr("gpscan was not found. Install gpscan and make sure it is on "
                 "PATH, or use a package that includes it."));
    return;
  }

  const auto outputDir = std::make_shared<QTemporaryDir>(
      QDir::temp().filePath(QStringLiteral("gpscan-viewer-XXXXXX")));
  if (!outputDir->isValid()) {
    showError(tr("Could not create a temporary folder for the scan.\n%1")
                  .arg(outputDir->errorString()));
    return;
  }

  auto *process = scanProcess = new QProcess(this);
  auto *progress =
      new QProgressDialog(tr("Scanning folder..."), tr("Cancel"), 0, 0, this);
  progress->setWindowTitle(tr("Scan Folder"));
  progress->setWindowModality(Qt::WindowModal);
  connect(progress, &QProgressDialog::canceled, process, &QProcess::kill);

  const auto diagnostics = std::make_shared<QByteArray>();
  const auto readDiagnostics = [process, diagnostics] {
    *diagnostics = (*diagnostics + process->readAllStandardError()).right(4096);
  };
  connect(process, &QProcess::readyReadStandardError, this, readDiagnostics);

  const auto finishScan = [this, process, progress] {
    const bool canceled = progress->wasCanceled();
    progress->hide();
    progress->deleteLater();
    process->deleteLater();
    scanProcess = nullptr;
    if (canceled) {
      statusBar()->showMessage(tr("Scan canceled"), 4000);
    }
    return !canceled;
  };
  connect(
      process, &QProcess::errorOccurred, this,
      [this, process, finishScan](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && finishScan()) {
          showError(
              tr("Could not start gpscan.\n%1").arg(process->errorString()));
        }
      },
      Qt::QueuedConnection);

  const QString outputName = QStringLiteral("scan.gpscan");
  connect(process, &QProcess::finished, this,
          [this, finishScan, readDiagnostics, diagnostics, outputDir,
           outputName, folder](int exitCode, QProcess::ExitStatus status) {
            if (!finishScan()) {
              return;
            }
            readDiagnostics();
            QString details = QString::fromUtf8(*diagnostics).trimmed();
            if (status != QProcess::NormalExit || exitCode != 0) {
              if (details.isEmpty()) {
                details = status == QProcess::CrashExit
                              ? tr("gpscan stopped unexpectedly.")
                              : tr("gpscan exited with code %1.").arg(exitCode);
              }
              showError(
                  tr("Failed to scan folder %1.\n%2").arg(folder, details));
              return;
            }
            if (loadModelFromPath(outputDir->filePath(outputName),
                                  tr("Failed to load the scan result."),
                                  folder) &&
                !details.isEmpty()) {
              QMessageBox warning(
                  QMessageBox::Warning, tr("Scan Completed with Warnings"),
                  tr("Some entries in %1 may have been skipped.").arg(folder),
                  QMessageBox::Ok, this);
              warning.setTextFormat(Qt::PlainText);
              warning.setDetailedText(details);
              warning.exec();
            }
          });

  process->setStandardInputFile(QProcess::nullDevice());
  process->setStandardOutputFile(QProcess::nullDevice());
  progress->show();
  process->start(
      program, {QStringLiteral("--quiet"), QStringLiteral("--output"),
                outputDir->filePath(outputName), QStringLiteral("--"), folder});
}

void ViewerWindow::reloadFile() {
  if (scanProcess) {
    return;
  }
  if (currentPath.isEmpty()) {
    statusBar()->showMessage(tr("No file to reload"));
    return;
  }
  if (currentIsFolderScan) {
    startFolderScan(currentPath);
    return;
  }
  loadModelFromPath(currentPath, tr("Failed to reload file."));
}

void ViewerWindow::showAbout() {
  QMessageBox box(this);
  box.setWindowTitle(tr("About gpscan_viewer"));
  const QString version = QCoreApplication::applicationVersion().isEmpty()
                              ? tr("(unknown)")
                              : QCoreApplication::applicationVersion();
#ifdef GPSCAN_VIEWER_REPO_URL
  const QString repoUrl = QStringLiteral(GPSCAN_VIEWER_REPO_URL);
#else
  const QString repoUrl =
      QStringLiteral("https://github.com/kojix2/gpscan_viewer");
#endif

  const QString grandPerspectiveUrl =
      QStringLiteral("https://grandperspectiv.sourceforge.net/");
  const QString qtUrl = QStringLiteral("https://www.qt.io/");
  const QString aboutText =
      tr("Yet another viewer for GrandPerspective scan data.") +
      QStringLiteral("<br>") + tr("Built with Qt.") +
      QStringLiteral("<br><br>") + tr("Version: %1").arg(version) +
      QStringLiteral("<br>") +
      tr("Repository: <a href=\"%1\">%1</a>").arg(repoUrl) +
      QStringLiteral("<br>") + tr("License: GPL-2.0-or-later") +
      QStringLiteral("<br><br>") +
      tr("Acknowledgements: Based on the macOS app GrandPerspective by Erwin "
         "Bonsma.") +
      QStringLiteral("<br>") +
      tr("<a href=\"%1\">%1</a>").arg(grandPerspectiveUrl) +
      QStringLiteral("<br>") + tr("License: GPL-2.0-or-later");
  box.setTextFormat(Qt::RichText);
  box.setText(aboutText);
  box.setTextInteractionFlags(Qt::TextBrowserInteraction);
  if (auto *label =
          box.findChild<QLabel *>(QStringLiteral("qt_msgbox_label"))) {
    label->setOpenExternalLinks(true);
  }

  QIcon appIcon = windowIcon();
  if (appIcon.isNull()) {
    appIcon = QIcon::fromTheme(QStringLiteral("gpscan_viewer"));
  }
  if (appIcon.isNull()) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList iconCandidates = {
        appDir + QStringLiteral("/../resources/gpscan_viewer.svg"),
        appDir + QStringLiteral(
                     "/../share/icons/hicolor/scalable/apps/gpscan_viewer.svg"),
        QStringLiteral(
            "/usr/share/icons/hicolor/scalable/apps/gpscan_viewer.svg")};
    for (const QString &path : iconCandidates) {
      if (QFileInfo::exists(path)) {
        appIcon = QIcon(path);
        break;
      }
    }
  }

  if (!appIcon.isNull()) {
    box.setIconPixmap(appIcon.pixmap(128, 128));
  }

  box.exec();
}

void ViewerWindow::changeColorMapping(int index) {
  CanvasWidget::ColorMappingMode mode =
      static_cast<CanvasWidget::ColorMappingMode>(index);
  canvas->setColorMappingMode(mode);
}

void ViewerWindow::updateSelection(TreeNode *node) {
  if (!node) {
    statusBar()->showMessage(tr("No selection"));
    return;
  }

  QString fullPath = Utils::buildFullPath(node);
  QString sizeText = canvas->displaySize(node);
  statusBar()->showMessage(tr("%1 | %2").arg(fullPath, sizeText));
}

void ViewerWindow::showError(const QString &message) {
  QMessageBox box(QMessageBox::Critical, tr("Error"), message, QMessageBox::Ok,
                  this);
  box.setTextFormat(Qt::PlainText);
  box.exec();
}

bool ViewerWindow::loadModelFromPath(const QString &path,
                                     const QString &failMessage,
                                     const QString &scannedFolder) {
  QApplication::setOverrideCursor(Qt::WaitCursor);

  QString error;
  std::shared_ptr<TreeModel> model = TreeReader::readFromFile(path, &error);

  QApplication::restoreOverrideCursor();

  if (!model) {
    showError(error.isEmpty() ? failMessage : error);
    return false;
  }

  currentIsFolderScan = !scannedFolder.isEmpty();
  currentPath = currentIsFolderScan ? scannedFolder : path;
  canvas->setModel(std::move(model));
  pages->setCurrentWidget(canvas);
  statusBar()->showMessage(currentIsFolderScan
                               ? tr("Scanned: %1").arg(currentPath)
                               : tr("Loaded: %1").arg(currentPath));
  return true;
}

void ViewerWindow::deletePath(const QString &path) {
  QFileInfo info(path);
  if (!Utils::canDeleteLocalPath(info)) {
    showError(tr("Cannot delete this path: %1").arg(path));
    return;
  }

  const bool isSymLink = info.isSymLink();
  const bool isDir = info.isDir();
  const QString canonical = info.canonicalFilePath();
  const QString linkTarget = info.symLinkTarget();
  QString prompt;
  if (isSymLink) {
    prompt = tr("Delete symlink \"%1\"?").arg(path);
  } else if (isDir) {
    prompt = tr("Delete folder \"%1\" and its contents?").arg(path);
  } else {
    prompt = tr("Delete file \"%1\"?").arg(path);
  }

  QMessageBox box(QMessageBox::Warning, tr("Delete"), prompt,
                  QMessageBox::Yes | QMessageBox::Cancel, this);
  box.setTextFormat(Qt::PlainText);
  box.setDefaultButton(QMessageBox::Cancel);
  if (box.exec() != QMessageBox::Yes) {
    return;
  }

  info.refresh();
  if (!Utils::canDeleteLocalPath(info) || info.isSymLink() != isSymLink ||
      info.isDir() != isDir || info.canonicalFilePath() != canonical ||
      info.symLinkTarget() != linkTarget) {
    showError(tr("The path changed while awaiting confirmation: %1").arg(path));
    return;
  }

  const bool ok = isDir && !isSymLink ? QDir(canonical).removeRecursively()
                                      : QFile::remove(path);
  if (!ok) {
    showError(tr("Failed to delete: %1").arg(path));
    return;
  }

  statusBar()->showMessage(tr("Deleted: %1").arg(path));
}
