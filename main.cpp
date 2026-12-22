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
#include <QTabWidget>
#include "intel/bundles.h"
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
#ifdef CYBER_INTEL_UI
    if (test && app.arguments().contains("--live-mod-test")) {
        try {
            auto live=core::testRoot/"live"/"mods";
            core::Status status;
            core::installMod("YL57xq9U","1.21.1",core::Loader::Fabric,live,status);
            auto scan=core::inspectMods(live,"1.21.1",core::Loader::Fabric);
            for (auto& entry:scan.before) qInfo()<<"Verified JAR"<<QString::fromStdString(core::u8(entry.second.filename()));
            return scan.known>=2 && scan.known==scan.before.size() && scan.additions.empty()?0:42;
        } catch (const std::exception& e) {qWarning()<<e.what();return 43;}
    }
#endif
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
            auto* picker=w.findChild<QComboBox*>("themePicker");
            auto* fold=w.findChild<QToolButton*>("toggleSidebar");
            if (!picker || picker->count()!=4 || !fold || !w.findChild<QWidget*>("homeSkin")) { app.exit(36);return; }
            for (int n:{1,2,3,0}) {
                picker->setCurrentIndex(n);
                if (w.property("scheme").toInt()!=n || !savePreview("theme-"+QString::number(n))) {app.exit(37);return;}
            }
            fold->click();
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
            steps->setSingleShot(true);
            QObject::connect(steps,&QTimer::timeout,&w,[&,steps,stack,savePreview,versions,step=0,retries=0]() mutable {
                const QStringList pages={"navMods","discoverTab","navPacks","discoverPacksTab","navSettings",
                                         "navLog","profileNav","navWorlds","navPlay","addInstance","navPlay","modsCard","modToggleButton","modToggleButton","navPlay","baseGame"};
                const QList<int> expected={1,1,2,2,3,4,5,6,0,0,0,1,1,1,0,0};
                // Cocoa can take longer to paint or persist the instance than a
                // single timer period. Never repeat an action while waiting.
                auto* installed=w.findChild<QListWidget*>("installedList");
                auto* toggle=w.findChild<QPushButton*>("modToggleButton");
                auto* worlds=w.findChild<QListWidget*>("worlds");
                bool pending=(step==10 && (versions->count()!=2 || !versions->currentData().toString().startsWith("pack:"))) ||
                    (step==8 && worlds && worlds->count()!=1) ||
                    (step==16 && versions->currentData().toString()!="1.21.1");
                if (step>=12 && step<=14 && installed) {
                    const QString wanted=step==13?"Atlas.jar.disabled":"Atlas.jar";
                    pending=installed->count()!=5 || installed->item(0)->text()!=wanted;
                    if (!pending && step!=14) {
                        installed->setCurrentRow(0);
                        pending=!toggle || !toggle->isEnabled();
                    }
                }
                if (pending && ++retries<=40) {steps->start(100);return;}
                if (pending) {
                    qWarning()<<"Timed out at step"<<step<<versions->currentData()<<versions->count()
                              <<(installed?installed->count():-1);
                    app.exit(39);return;
                }
                retries=0;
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
                        auto* tasks=w.findChild<QPushButton*>("tasks");
                        auto* center=w.findChild<QDialog*>("activityCenter");
                        auto* tabs=w.findChild<QTabWidget*>("activityTabs");
                        if (!tasks || !center || !tabs || tabs->count()!=5) {app.exit(23);return;}
                        tasks->click();
                        if (!center->isVisible()) {app.exit(24);return;}
                        tabs->setCurrentIndex(3);
                        center->hide();
                        try {
                            Target fixture;
                            fixture.dir=core::testRoot/"sample";
                            fixture.mc="1.21.1";fixture.loaderVersion="0.16.9";
                            core::fs::create_directories(fixture.dir/"mods");
                            std::ofstream(fixture.dir/"mods"/"Example.jar")<<"sample";
                            std::ofstream(fixture.dir/"mods"/"Old.jar.disabled")<<"disabled";
                            std::ofstream(fixture.dir/"options.txt")<<"private";
                            auto path=QString::fromStdString(core::u8(core::testRoot/"export.mrpack"));
                            core::Status status;
                            bundles::writePack(fixture,"Test",path,status);
                            auto slug=bundles::readPack(path,{"1.21.1"},status);
                            core::Profile restored;
                            if (!core::loadProfile(slug,restored) || restored.mcVersion!="1.21.1" ||
                                restored.loaderVersion!=fixture.loaderVersion ||
                                core::sha1File(restored.dir/"mods"/"Example.jar")!=core::sha1File(fixture.dir/"mods"/"Example.jar") ||
                                core::fs::exists(restored.dir/"mods"/"Old.jar.disabled") || core::fs::exists(restored.dir/"options.txt"))
                                {app.exit(25);return;}
                            qInfo()<<"MRPACK export/import passed";
                        } catch (const std::exception& e) {qWarning()<<e.what();app.exit(26);return;}
                        if (!w.smokeActivity()) {app.exit(32);return;}
                        if (!w.smokeServer()) {app.exit(33);return;}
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
                            QTimer::singleShot(550,&w,[&,mods,packs,savePreview]{
                                if (!savePreview("catalog-modpacks")) {app.exit(21);return;}
                                if (mods->count()<2 || !packs->count()) {app.quit();return;}
                                auto* first=mods->itemWidget(mods->item(1));
                                auto* second=packs->itemWidget(packs->item(0));
                                for (auto* card:{first,second}) {
                                    auto* heart=card->findChild<QPushButton*>("likeProject");
                                    if (!heart) {app.exit(27);return;}
                                    heart->click();
                                }
                                w.findChild<QPushButton*>("favorites")->click();
                                QTimer::singleShot(480,&w,[&,first]{
                                    auto* center=w.findChild<QDialog*>("activityCenter");
                                    auto* likes=w.findChild<QListWidget*>("favoriteList");
                                    auto dir=qEnvironmentVariable("CYBER_PREVIEW_DIR");
                                    if (!likes || likes->count()!=2 || !center->grab().save(dir+"/favorites.png")) {app.exit(28);return;}
                                    qInfo()<<"Saved favorites"<<likes->count();
                                    center->hide();
                                    static_cast<QPushButton*>(first)->click();
                                    auto* project=w.findChild<QDialog*>("projectDetail");
                                    if (!project) {app.exit(29);return;}
                                    auto* check=new QTimer(project);
                                    QObject::connect(check,&QTimer::timeout,project,[&,project,dir,check,n=0]() mutable {
                                        auto* choice=project->findChild<QComboBox*>("versionChoice");
                                        if (!choice) {app.exit(30);return;}
                                        if (choice->count()==0 && ++n<24) return;
                                        check->stop();
                                        qInfo()<<"Project versions"<<choice->count();
                                        if (!project->grab().save(dir+"/project.png")) {app.exit(31);return;}
                                        if (choice->count()>1) {
                                            choice->setCurrentIndex(1);
                                            auto* versions=project->findChild<QListWidget*>("projectVersions");
                                            if (!versions || versions->currentRow()!=1 || choice->currentData().toString().isEmpty()) {
                                                app.exit(34);return;
                                            }
                                            qInfo()<<"Selected second compatible version";
                                        }
                                        // Close the active modal before asking Cocoa to terminate.
                                        project->reject();
                                        QTimer::singleShot(150,&w,[&]{
                                            if (QApplication::activeModalWidget() || !w.close()) {app.exit(35);return;}
                                            qInfo()<<"Project and launcher windows closed";
                                            app.exit(0);
                                        });
                                    });
                                    check->start(250);
                                });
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
                    QTimer::singleShot(150,&w,[&]{
                        auto* dialog=w.findChild<QDialog*>("instanceEditor");
                        if (!dialog || !dialog->isVisible()) {app.exit(13);return;}
                        dialog->findChild<QLineEdit*>("instanceName")->setText("Highlands");
                        dialog->findChild<QComboBox*>("instanceLoader")->setCurrentIndex(1);
                        dialog->findChild<QSpinBox*>("instanceMemory")->setValue(4);
                        dialog->findChild<QPushButton*>("saveInstance")->click();

                    });
                }
                if (step==8) {
                    auto* fold=w.findChild<QToolButton*>("toggleSidebar");
                    if (!fold || w.findChild<QWidget*>("sidebar")->width()<150) {app.exit(38);return;}
                }
                if (step==9) w.findChild<QToolButton*>("toggleSidebar")->click();
                if (step==10) w.resize(1000,670);
                if (step==14) w.resize(1180,756);
                ++step;
                tab->click();
                steps->start(375);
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
