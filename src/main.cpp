#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QIcon>
#include <QString>
#include <QTextStream>

#include "ViewerWindow.h"

int main(int argc, char *argv[]) {
  auto setupParser = [](QCommandLineParser &parser) {
    parser.setApplicationDescription(
        QObject::tr("Yet another viewer for GrandPerspective scan data."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QObject::tr("file"),
                                 QObject::tr("Path to .gpscan or .xml file."),
                                 QStringLiteral("[file]"));
  };

  auto setApplicationInfo = [] {
    QCoreApplication::setApplicationName("gpscan_viewer");
#ifdef GPSCAN_VIEWER_VERSION
    QCoreApplication::setApplicationVersion(
        QStringLiteral(GPSCAN_VIEWER_VERSION));
#endif
  };

  for (int i = 1; i < argc; ++i) {
    const QString arg = QString::fromLocal8Bit(argv[i]);
    if (arg == QStringLiteral("--")) {
      break;
    }
    if (arg == QStringLiteral("-h") || arg == QStringLiteral("--help") ||
        arg == QStringLiteral("--help-all") || arg == QStringLiteral("-v") ||
        arg == QStringLiteral("--version")) {
      QCoreApplication app(argc, argv);
      setApplicationInfo();
      QCommandLineParser parser;
      setupParser(parser);
      parser.process(app);
      return 0;
    }
  }

  QApplication app(argc, argv);
  setApplicationInfo();
#ifdef Q_OS_LINUX
  const QString flatpakId = qEnvironmentVariable("FLATPAK_ID");
  if (!flatpakId.isEmpty()) {
    app.setDesktopFileName(flatpakId);
  }
#endif
#ifdef Q_OS_WIN
  app.setWindowIcon(QIcon(QStringLiteral(":/gpscan_viewer.ico")));
#endif
  QCommandLineParser parser;
  setupParser(parser);
  parser.process(app);
  const QStringList positionalArgs = parser.positionalArguments();
  if (positionalArgs.size() > 1) {
    QTextStream(stderr) << QObject::tr("Expected at most one scan file.")
                        << Qt::endl;
    return 2;
  }

  ViewerWindow window;
  window.resize(800, 540);
  window.show();

  if (!positionalArgs.isEmpty()) {
    window.openFilePath(QFileInfo(positionalArgs.first()).absoluteFilePath());
  }

  return app.exec();
}
