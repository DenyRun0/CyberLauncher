#include "mainwindow.h"
#include <QApplication>
#include <QComboBox>
#include <QTemporaryDir>
#include <QToolButton>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationVersion(QString::fromLatin1(core::launcherVersion));
    QApplication::setApplicationName("CyberLauncher");
    const bool test=app.arguments().contains("--smoke-test");
    std::unique_ptr<QTemporaryDir> scratch;
    if (test) {
        scratch=std::make_unique<QTemporaryDir>();
        if (!scratch->isValid()) return 2;
        core::testRoot=core::fs::u8path(scratch->path().toStdString());
    }
    MainWindow w;
    w.show();
    if (test) {
        QTimer::singleShot(200,&w,[&]{
            auto* loaders=w.findChild<QComboBox*>("loaderBox");
            auto* versions=w.findChild<QComboBox*>("versionBox");
            if (!loaders || loaders->count()!=4 || !versions || versions->count()!=1) { app.exit(3);return; }
            for (auto name:{"navMods","navPacks","navSettings","navLog","profileNav","navPlay"}) {
                auto* tab=w.findChild<QToolButton*>(name);
                if (!tab) { app.exit(4); return; }
                tab->click();
            }
            QTimer::singleShot(240,&app,&QCoreApplication::quit);
        });
    }
    return app.exec();
}
