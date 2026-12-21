#include "mainwindow.h"
#include <QApplication>
#include <QComboBox>
#include <QTemporaryDir>
#include <QToolButton>
#ifdef CYBER_INTEL_UI
#include <QDir>
#include <QPushButton>
#include <QStackedWidget>
#include <QDebug>
#endif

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
#ifdef CYBER_INTEL_UI
            auto* stack=w.findChild<QStackedWidget*>("stack");
            auto* home=w.findChild<QToolButton*>("navPlay");
            auto* kind=w.findChild<QComboBox*>("contentType");
            auto* language=w.findChild<QComboBox*>("languageBox");
            if (!stack || !home || !kind || !language || stack->count()!=6) { app.exit(5);return; }
            const QString dir=qEnvironmentVariable("CYBER_PREVIEW_DIR");
            auto savePreview=[&w,dir](const QString& file) {
                if(dir.isEmpty()) return true;
                qInfo()<<"Intel UI"<<file<<w.size()<<"minimum"<<w.minimumSizeHint();
                return QDir().mkpath(dir) && w.grab().save(QDir(dir).filePath(file+".png"));
            };
            if (!savePreview("home")) { app.exit(6);return; }
            int i=0;
            for(auto name:{"modsCard","shadersCard","resourcesCard"}) {
                auto* card=w.findChild<QPushButton*>(name);
                if(!card || !card->isVisible()) {app.exit(7);return;}
                card->click();
                if(stack->currentIndex()!=1 || kind->currentIndex()!=i++) {app.exit(8);return;}
                home->click();
            }
            kind->setCurrentIndex(0);
            language->setCurrentIndex(1);
            if (w.findChild<QPushButton*>("modsCard")->text()!="Mods") {app.exit(9);return;}
            language->setCurrentIndex(0);
            auto* steps=new QTimer(&w);
            QObject::connect(steps,&QTimer::timeout,&w,[&,steps,stack,savePreview,step=0]() mutable {
                const QStringList pages={"navMods","navPacks","navSettings","navLog","profileNav","navPlay"};
                if(step>0) {
                    if(stack->currentIndex()!=step%6 || !savePreview(pages.at(step-1))) {app.exit(10);return;}
                    if(step==6) {app.quit();return;}
                }
                auto* tab=w.findChild<QToolButton*>(pages.at(step));
                if (!tab) {app.exit(4);return;}
                if (step==5) w.resize(1000,670);
                tab->click();
                ++step;
            });
            steps->start(320);
#else
            for (auto name:{"navMods","navPacks","navSettings","navLog","profileNav","navPlay"}) {
                auto* tab=w.findChild<QToolButton*>(name);
                if (!tab) { app.exit(4); return; }
                tab->click();
            }
            QTimer::singleShot(240,&app,&QCoreApplication::quit);
#endif
        });
    }
    return app.exec();
}
