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
#include <QListWidget>
#include <QLineEdit>
#include <QSpinBox>
#include <QDialog>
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
#ifdef CYBER_INTEL_UI
        const auto folder=core::instanceDir("1.21.1",core::Loader::Vanilla)/"saves"/"Test world";
        core::fs::create_directories(folder);
        std::ofstream(folder/"level.dat")<<"fixture";
#endif
    }
    MainWindow w;
    w.show();
    if (test) {
        QTimer::singleShot(650,&w,[&]{
            auto* loaders=w.findChild<QComboBox*>("loaderBox");
            auto* versions=w.findChild<QComboBox*>("versionBox");
            if (!loaders || loaders->count()!=4 || !versions || versions->count()!=1) { app.exit(3);return; }
#ifdef CYBER_INTEL_UI
            auto* stack=w.findChild<QStackedWidget*>("stack");
            auto* home=w.findChild<QToolButton*>("navPlay");
            auto* kind=w.findChild<QComboBox*>("contentType");
            auto* language=w.findChild<QComboBox*>("languageBox");
            if (!stack || !home || !kind || !language || stack->count()!=7) { app.exit(5);return; }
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
            QObject::connect(steps,&QTimer::timeout,&w,[&,steps,stack,savePreview,versions,step=0]() mutable {
                const QStringList pages={"navMods","discoverTab","navPacks","discoverPacksTab","navSettings",
                                         "navLog","profileNav","navWorlds","navPlay","addInstance","navPlay","modsCard","modToggleButton","modToggleButton","navPlay","baseGame"};
                const QList<int> expected={1,1,2,2,3,4,5,6,0,0,0,1,1,1,0,0};
                if(step>0) {
                    const auto filename=step==15?QString("instance"):step==16?QString("quickLaunch"):pages.at(step-1);
                    if(stack->currentIndex()!=expected.at(step-1) || !savePreview(filename)) {app.exit(10);return;}
                    if(step==8 && w.findChild<QListWidget*>("worlds")->count()!=1) {app.exit(11);return;}
                    if(step==10 && (versions->count()!=2 || !versions->currentData().toString().startsWith("pack:")
                        || versions->currentData(Qt::UserRole+4).toInt()!=4)) {app.exit(12);return;}
                    if (step==10) {
                        core::Profile created;
                        if (!core::loadProfile(versions->currentData().toString().mid(5).toStdString(),created)) {app.exit(14);return;}
                        for (const char* filename:{"Atlas.jar","Compass.jar","Daybreak.jar","Highlands.jar","Lantern.jar"})
                            std::ofstream(created.dir/"mods"/filename)<<"fixture";
                    }
                    if (step>=12 && step<=14) {
                        auto* list=w.findChild<QListWidget*>("installedList");
                        if (!list || !list->isVisible() || list->count()!=5 ||
                           list->item(0)->text()!=(step==13?"Atlas.jar.disabled":"Atlas.jar")) {app.exit(15);return;}
                        list->setCurrentRow(0);
                        if(step==12 && !savePreview("installed")) {app.exit(16);return;}
                    }
                    if (step==16 && versions->currentData().toString()!="1.21.1") {app.exit(17);return;}
                    if (step==pages.size()) {
                        steps->stop();
                        auto* mods=w.findChild<QListWidget*>("modResults");
                        auto* packs=w.findChild<QListWidget*>("packResults");
                        auto* packVersion=w.findChild<QComboBox*>("packVersion");
                        auto* modVersion=w.findChild<QComboBox*>("modVersion");
                        if (!mods || !packs || !packVersion || !modVersion ||
                            modVersion->currentData().toString()!="1.21.1" ||
                            packVersion->findData("1.21.1")<0) {app.exit(18);return;}
                        w.findChild<QToolButton*>("navMods")->click();
                        auto switchSection=[&w](int index) {
                            for (auto* b:w.findChildren<QPushButton*>("catalogSection")) {
                                if (b->isVisible() && b->property("section").toInt()==index) {
                                    b->click();
                                    return b;
                                }
                            }
                            return static_cast<QPushButton*>(nullptr);
                        };
                        if (!switchSection(1) || stack->currentIndex()!=2 ||
                            !switchSection(0) || stack->currentIndex()!=1) {app.exit(19);return;}
                        // Only previews use the public catalog. Offline smoke tests stop here.
                        if (qEnvironmentVariableIsEmpty("CYBER_PREVIEW_DIR")) {app.quit();return;}
                        mods->setFocus();
                        QMetaObject::invokeMethod(&w,"on_modSearchButton_clicked",Qt::DirectConnection);
                        QMetaObject::invokeMethod(&w,"on_packSearchButton_clicked",Qt::DirectConnection);
                        auto* wait=new QTimer(&w);
                        QObject::connect(wait,&QTimer::timeout,&w,[&,wait,mods,packs,savePreview,ticks=0]() mutable {
                            auto icons=[](QListWidget* list) {
                                int count=0;
                                for (int i=0;i<list->count();++i)
                                    if (!list->item(i)->data(Qt::UserRole+1).toBool()) ++count;
                                return count;
                            };
                            if (++ticks<60 && (icons(mods)<20 || icons(packs)<20)) return;
                            wait->stop();
                            qInfo()<<"Catalog icons"<<icons(mods)<<"/"<<mods->count()
                                   <<"mods and"<<icons(packs)<<"/"<<packs->count()<<"modpacks";
                            for (auto* list:{mods,packs}) if (list->count()) {
                                auto* first=list->itemWidget(list->item(0));
                                if (!first || first->x()!=0 || !first->findChild<QPushButton*>("installProject")) {
                                    app.exit(22);return;
                                }
                            }
                            if (!savePreview("catalog-mods")) {app.exit(20);return;}
                            w.findChild<QToolButton*>("navPacks")->click();
                            QTimer::singleShot(550,&w,[&,savePreview]{
                                if (!savePreview("catalog-modpacks")) {app.exit(21);return;}
                                app.quit();
                            });
                        });
                        wait->start(250);
                        return;
                    }
                }
                auto* tab=w.findChild<QAbstractButton*>(pages.at(step));
                if (!tab) {app.exit(4);return;}
                if (step==9) {
                    steps->stop();
                    QTimer::singleShot(150,&w,[&,steps]{
                        auto* dialog=w.findChild<QDialog*>("instanceEditor");
                        if (!dialog || !dialog->isVisible()) {app.exit(13);return;}
                        dialog->findChild<QLineEdit*>("instanceName")->setText("Highlands");
                        dialog->findChild<QComboBox*>("instanceLoader")->setCurrentIndex(1);
                        dialog->findChild<QSpinBox*>("instanceMemory")->setValue(4);
                        dialog->findChild<QPushButton*>("saveInstance")->click();
                        steps->start();
                    });
                }
                if (step==10) w.resize(1000,670);
                if (step==14) w.resize(1180,756);
                if (step==12 || step==13) {
                    ++step;
                    QTimer::singleShot(200,tab,[tab]{tab->click();});
                    return;
                }
                ++step;
                tab->click();
            });
            steps->start(400);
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
