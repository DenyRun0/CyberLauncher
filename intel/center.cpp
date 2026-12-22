#include "view.h"
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QThread>
#include <QEventLoop>
#include <QDebug>

using namespace extras;
using namespace desktopui;

void MainWindow::setupCenter() {
    auto* d=desktop;
    auto* dialog=d->center=new QDialog(this);
    dialog->setObjectName("activityCenter");
    dialog->setWindowModality(Qt::WindowModal);
    dialog->resize(840,510);
    auto* frame=new QVBoxLayout(dialog);
    frame->setContentsMargins(20,18,20,18);
    auto* tabs=d->tools=new QTabWidget;
    tabs->setObjectName("activityTabs");
    frame->addWidget(tabs);
    auto page=[&](Mark icon){
        auto* area=new QWidget;
        auto* layout=new QVBoxLayout(area);
        layout->setContentsMargins(14,20,14,14);
        layout->setSpacing(14);
        tabs->addTab(area,QIcon(glyph(icon,16)),QString());
        return layout;
    };
    auto list=[] {
        auto* items=new QListWidget;
        items->setIconSize({42,42});
        items->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        items->setWordWrap(true);
        return items;
    };
    auto* downloads=page(Save);
    downloads->addWidget(d->transferTitle=caption("sectionHeading"));
    fitText(d->transferTitle);
    downloads->addWidget(d->transferProgress=new QProgressBar);
    d->transferProgress->setObjectName("transferProgress");
    d->transferProgress->setTextVisible(false);
    downloads->addWidget(d->rate=caption("detail"));
    downloads->addWidget(d->queue=list(),1);
    auto* actions=new QHBoxLayout;
    downloads->addLayout(actions);
    actions->addWidget(d->pauseQueue=new QPushButton);
    actions->addWidget(d->stopTransfer=new QPushButton);
    actions->addStretch();
    actions->addWidget(d->clearQueue=new QPushButton);
    connect(d->pauseQueue,&QPushButton::clicked,this,[this,d]{
        if (sh.st.busy) core::pauseLaunch=!core::pauseLaunch;
        else {
            d->hold=!d->hold;
            if (d->meter) d->meter->paused=d->hold;
        }
        refreshCenter();
    });
    connect(d->stopTransfer,&QPushButton::clicked,this,[this,d]{
        if (sh.st.busy) {core::cancelLaunch=true;core::pauseLaunch=false;}
        else if (d->meter) {d->meter->cancelled=true;d->meter->paused=false;d->hold=false;}
    });
    connect(d->clearQueue,&QPushButton::clicked,this,[d]{
        while (d->jobs.size()>(d->meter?1u:0u)) {
            d->jobs.pop_back();
            delete d->queue->takeItem(d->queue->count()-1);
        }
        if (d->jobs.empty()) d->hold=false;
    });
    auto* saved=page(Heart);
    saved->addWidget(d->savedHint=caption("detail"));
    saved->addWidget(d->likes=list(),1);
    d->likes->setObjectName("favoriteList");
    connect(d->likes,&QListWidget::itemActivated,this,[this](QListWidgetItem* item){
        auto id=item->data(Qt::UserRole).toString().toStdString();
        if (!favorites.contains(id)) return;
        const auto& data=favorites.at(id);
        core::ModHit hit;
        hit.projectId=id;hit.title=data.value("title",id);hit.author=data.value("author","");
        hit.description=data.value("description","");
        auto kind=data.value("kind","mod");
        desktop->center->hide();
        openProject(hit,kind);
    });
    auto* updates=page(Refresh);
    updates->addWidget(d->updateText=caption("detail"));
    d->updateText->setWordWrap(true);
    updates->addWidget(d->updates=list(),1);
    auto* row=new QHBoxLayout;
    updates->addLayout(row);
    row->addWidget(d->scan=actionButton("scanUpdates",Refresh));
    row->addStretch();
    row->addWidget(d->updateAll=actionButton("primaryAction",Save));
    connect(d->scan,&QPushButton::clicked,this,&MainWindow::scanUpdates);
    connect(d->updateAll,&QPushButton::clicked,this,[this,d]{
        if (locked() || d->reviewKey!=modsContext || d->report.changes.empty()) return;
        auto prompt=local("Створити резервну копію та встановити всі оновлення?",
                          "Back up current files and apply all updates?");
        if (!d->report.issues.empty()) prompt+="\n"+qs(d->report.issues).left(600);
        if (QMessageBox::question(d->center,"Modrinth",prompt,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        auto changes=d->report.changes;
        enqueue(local("Оновлення модів","Mod updates"),"updates:"+d->reviewKey,[changes](core::Status&){
            core::applyModChanges(changes,core::uniqueBackup(core::rootDir(),"mods"));
            return std::string();
        });
        d->report={};
        d->updates->clear();
        d->tools->setCurrentIndex(0);
    });
    auto* transfer=page(Layers);
    transfer->addWidget(d->sharingHint=caption("sectionHeading"));
    d->sharingHint->setWordWrap(true);
    transfer->addWidget(d->folderImport=actionButton("folderImport",Folder));
    transfer->addWidget(d->packImport=actionButton("packImport",Add));
    transfer->addWidget(d->packExport=actionButton("primaryAction",Save));
    transfer->addWidget(d->archiveNote=caption("detail"));
    d->archiveNote->setWordWrap(true);
    transfer->addStretch();
    connect(d->folderImport,&QPushButton::clicked,this,[this]{importInstance(true);});
    connect(d->packImport,&QPushButton::clicked,this,[this]{importInstance(false);});
    connect(d->packExport,&QPushButton::clicked,this,&MainWindow::exportInstance);
    auto* history=page(Bell);
    history->addWidget(d->messages=list(),1);
    history->addWidget(d->clearNotices=new QPushButton,0,Qt::AlignRight);
    connect(d->clearNotices,&QPushButton::clicked,this,[this,d]{
        notices=core::json::array();d->messages->clear();d->unread=0;saveConfig();
    });
    connect(tabs,&QTabWidget::currentChanged,this,[this,d](int index){
        if (index==1) refreshFavorites();
        if (index==2) scanUpdates();
        if (index==4) d->unread=0;
        auto* page=d->tools->currentWidget();
        auto* fade=new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(fade);
        auto* anim=new QPropertyAnimation(fade,"opacity",fade);
        anim->setStartValue(.45);anim->setEndValue(1.0);anim->setDuration(180);
        connect(anim,&QPropertyAnimation::finished,page,[page,fade]{
            QTimer::singleShot(0,page,[page,fade]{if (page->graphicsEffect()==fade) page->setGraphicsEffect(nullptr);});
        });
        anim->start();
    });
    auto* stats=qobject_cast<QVBoxLayout*>(ui->stack->widget(5)->layout());
    auto* graph=new QFrame;
    graph->setProperty("class","card");
    auto* grid=new QGridLayout(graph);
    grid->addWidget(d->statsLabel=caption("detail"),0,0,1,7);
    for (int i=0;i<7;++i) {
        auto* bar=new QProgressBar;
        bar->setObjectName("dayBar");bar->setTextVisible(false);
        bar->setOrientation(Qt::Vertical);
        bar->setFixedSize(26,48);
        grid->addWidget(bar,1,i,Qt::AlignCenter);
        d->bars.append(bar);
        auto* label=caption("dayTime");
        grid->addWidget(label,2,i,Qt::AlignCenter);
        d->dayLabels.append(label);
    }
    stats->insertWidget(2,graph);
    connect(profileNav,&QToolButton::clicked,this,&MainWindow::refreshDays);
}

void MainWindow::translateCenter() {
    auto* d=desktop;
    d->center->setWindowTitle(local("Центр керування · CyberLauncher","Activity · CyberLauncher"));
    const QStringList titles={local("Завантаження","Downloads"),local("Вибране","Favorites"),
        local("Оновлення","Updates"),local("Збірки","Instances"),local("Сповіщення","Notifications")};
    for (int i=0;i<titles.size();++i) d->tools->setTabText(i,titles.at(i));
    d->saved->setToolTip(titles.at(1));
    d->tasks->setToolTip(titles.first());
    d->sharing->setText(local("Імпорт і експорт","Import & export"));
    d->saved->setAccessibleName(titles.at(1));
    d->bell->setAccessibleName(titles.at(4));
    modReview->setText(local("Оновлення","Updates"));
    d->clearQueue->setText(local("Очистити чергу","Clear pending"));
    d->stopTransfer->setText(local("Скасувати","Cancel"));
    d->scan->setText(local("Перевірити знову","Check again"));
    d->updateAll->setText(local("Оновити всі","Update all"));
    d->folderImport->setText(local("Перенести з папки іншого лаунчера","Import another launcher's game folder"));
    d->packImport->setText(local("Імпортувати .mrpack","Import .mrpack"));
    d->packExport->setText(local("Експортувати активну збірку в .mrpack","Export current instance as .mrpack"));
    d->archiveNote->setText(local("Імпорт створює окрему збірку. Експорт включає моди, шейдери й ресурспаки. Світи, облікові дані та особисті налаштування залишаються на комп’ютері.",
        "Imports create a separate instance. Exports include mods, shaders and resource packs. Worlds, credentials and personal settings stay on this computer."));
    d->clearNotices->setText(local("Очистити сповіщення","Clear notifications"));
    d->messages->clear();
    for (const auto& n:notices) if (n.is_string()) d->messages->insertItem(0,qs(n.get<std::string>()));
    refreshDays();
}

void MainWindow::openCenter(int tab) {
    auto* d=desktop;
    if (tab==2 && tab==d->tools->currentIndex()) scanUpdates();
    if (tab==1) refreshFavorites();
    d->tools->setCurrentIndex(tab);
    d->center->show();d->center->raise();d->center->activateWindow();
    refreshCenter();
}

void MainWindow::postNotice(const QString& message,bool failed) {
    if (message.isEmpty()) return;
    const auto line=QDateTime::currentDateTime().toString("dd.MM  HH:mm")+(failed?"   !   ":"   ·   ")+message.left(700);
    auto* d=desktop;
    notices.push_back(line.toStdString());
    d->messages->insertItem(0,line);
    if (failed) d->messages->item(0)->setForeground(QColor("#ffa398"));
    if (notices.size()>60) {
        notices.erase(notices.begin());
        delete d->messages->takeItem(d->messages->count()-1);
    }
    ++d->unread;
    sh.st.log(message.toStdString());
    saveConfig();
}

bool MainWindow::smokeActivity() {
    if (core::testRoot.empty()) return false;
    auto* d=desktop;
    openCenter(0);
    auto counter=std::make_shared<std::atomic<int>>(0);
    auto job=[counter](core::Status& status) {
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        core::checkCancel();
        status.progress=.5f;
        ++*counter;
        return std::string();
    };
    enqueue("Test A","test-a",job);
    enqueue("Test B","test-b",job);
    d->pauseQueue->click();
    if (!d->hold || !d->meter || !d->meter->paused || d->jobs.size()!=2) return false;
    auto wait=[&](int ms,bool untilEmpty) {
        QElapsedTimer clock;clock.start();
        while (clock.elapsed()<ms && (!untilEmpty || !d->jobs.empty())) {
            QApplication::processEvents(QEventLoop::AllEvents,15);
            QThread::msleep(10);
        }
    };
    wait(200,false);
    if (*counter!=0) return false;
    d->pauseQueue->click();
    wait(2500,true);
    d->center->hide();
    if (*counter!=2 || !d->jobs.empty()) return false;
    const auto today=QDate::currentDate();
    const auto midnight=today.startOfDay().toSecsSinceEpoch();
    recordDays(midnight+40,100);
    if (daily.value(today.toString(Qt::ISODate).toStdString(),0)!=40 ||
        daily.value(today.addDays(-1).toString(Qt::ISODate).toStdString(),0)!=60) return false;
    daily=core::json::object();
    refreshDays();
    skinGallery();
    wait(160,false);
    auto* gallery=findChild<QDialog*>("skinGallery");
    auto* skins=findChild<QListWidget*>("skins");
    if (!gallery || !skins || skins->count()<3) return false;
    auto dir=qEnvironmentVariable("CYBER_PREVIEW_DIR");
    if (!dir.isEmpty() && !gallery->grab().save(dir+"/skins.png")) return false;
    gallery->close();
    wait(60,false);
    cyberFix();
    wait(300,false);
    auto* report=findChild<QDialog*>("cyberFixReport");
    if (!report || !report->isVisible()) return false;
    if (!dir.isEmpty() && !report->grab().save(dir+"/cyberfix.png")) return false;
    report->reject();
    qInfo()<<"CyberFix report opened";
    qInfo()<<"Pause/resume, ordered queue, daily statistics and skin gallery passed";
    return true;
}
