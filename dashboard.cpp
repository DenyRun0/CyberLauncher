#include "extras.h"
#include "skinview.h"
#include "skincatalog.h"
#include <QMenu>
#include "presence.h"
#include <QColorDialog>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QTimer>
using namespace extras;

void MainWindow::setupExtras() {
    setWindowTitle("CyberLauncher "+QString::fromLatin1(core::launcherVersion));
    setWindowIcon(QIcon(":/logo.png"));
    presence=new Presence(this);
    profileNav=new QToolButton(ui->sidebar);
    profileNav->setObjectName("profileNav");
    profileNav->setCheckable(true);
    profileNav->setAutoExclusive(true);
    profileNav->setFixedSize(84,64);
    profileNav->setIcon(QIcon(":/logo.png"));
    profileNav->setIconSize(QSize(28,28));
    profileNav->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    ui->sidebarLayout->insertWidget(ui->sidebarLayout->count()-1,profileNav);
    auto* profilePage=new QWidget;
    auto* statsLayout=new QVBoxLayout(profilePage);
    statsLayout->setContentsMargins(32,24,32,24);
    statsLayout->setSpacing(16);
    profileHeading=new QLabel;
    profileHeading->setProperty("class","pageTitle");
    profileHeading->setTextFormat(Qt::PlainText);
    profileSummary=new QLabel;
    profileSummary->setTextFormat(Qt::PlainText);
    profileList=new QListWidget;
    statsLayout->addWidget(profileHeading);
    statsLayout->addWidget(profileSummary);
    statsLayout->addWidget(profileList,1);
    ui->stack->addWidget(profilePage);
    connect(profileNav,&QToolButton::clicked,this,[this,profilePage]{
        refreshStatistics();
        ui->stack->setCurrentWidget(profilePage);
    });
    baseStyle=styleSheet();
    auto button=[this](QBoxLayout* row,auto action) {
        auto* btn=new QPushButton(this);
        row->addWidget(btn);
        connect(btn,&QPushButton::clicked,this,action);
        return btn;
    };
    auto* accountRow=ui->topBarRow;
    loginBtn=button(accountRow,&MainWindow::signIn);
    auto* controls=new QHBoxLayout;
    controls->addWidget(ui->statusLabel,1);
    pauseBtn=button(controls,[]{ core::pauseLaunch=!core::pauseLaunch; });
    cancelBtn=button(controls,[]{ core::cancelLaunch=true; core::pauseLaunch=false; });
    pauseBtn->hide(); cancelBtn->hide();
    ui->pagePlayLayout->insertLayout(ui->pagePlayLayout->indexOf(ui->progressBar)+1,controls);
    auto* bottom=new QHBoxLayout;
#ifndef CYBER_INTEL_UI
    auto* recents=new QVBoxLayout;
    recentTitle=new QLabel(this);
    recentTitle->setProperty("class","caption");
    recents->addWidget(recentTitle);
    for (size_t i=0;i<3;++i) {
        auto* btn=button(recents,[this,i]{
            if (locked() || i>=recent.size()) return;
            const auto& j=recent.at(i);
            auto idx=ui->versionBox->findData(qs(j.value("id","")));
            if (idx<0) { error(this,local("Версія недоступна","Version unavailable"));return; }
            ui->versionBox->setCurrentIndex(idx);
            ui->loaderBox->setCurrentIndex(j.value("loader",0));
        });
        btn->setStyleSheet("text-align:left; padding: 7px 12px;");
        recentButtons.push_back(btn);
    }
    recents->addStretch();
    homeInfo=new QLabel(this);
    homeInfo->setWordWrap(true);
    homeInfo->setProperty("class","muted");
    recents->addWidget(homeInfo);
    bottom->addLayout(recents,3);
#endif
    auto* tools=new QVBoxLayout;
    serverBtn=button(tools,&MainWindow::showServers);
    backupBtn=button(tools,&MainWindow::backup);
    newsBtn=button(tools,[]{ QDesktopServices::openUrl(QUrl("https://www.minecraft.net/en-us/articles")); });
    tools->addStretch();
    bottom->addLayout(tools,2);
    auto* preview=new QVBoxLayout;
    skin=new SkinView(this);
    preview->addWidget(skin,1);
    skinBtn=button(preview,[this]{
#ifdef CYBER_INTEL_UI
        skinGallery();
#else
        QMenu menu(this);
        auto* online=menu.addAction(local("Каталог скінів","Skin catalog"));
        auto* png=menu.addAction(local("Додати PNG","Add PNG"));
        auto* action=menu.exec(skinBtn->mapToGlobal(QPoint(0,skinBtn->height())));
        if (action==online) {
            openSkinCatalog(this,[this](const QString& path){
                if (!skin->load(path)) return;
                skinPath=path;
                skin->show();
                saveConfig();
            });
        }
        if (action!=png) return;
        auto file=QFileDialog::getOpenFileName(this,"Skin 64 × 64",{},"PNG (*.png)");
        if (file.isEmpty()) return;
        if (!skin->load(file)) { error(this,local("Потрібен PNG 64 × 64","Choose a 64 × 64 PNG")); return; }
        skinPath=file;
        skin->show();
        saveConfig();
#endif
    });
    bottom->addLayout(preview,1);
    ui->pagePlayLayout->insertLayout(ui->pagePlayLayout->count()-1,bottom,1);
    auto* prefs=new QHBoxLayout;
    settingsBtn=button(prefs,&MainWindow::showServices);
    updateBtn=button(prefs,[this]{checkRelease(false);});
    ui->pageSettingsLayout->insertLayout(2,prefs);
    auto* logs=new QHBoxLayout;
    logsBtn=button(logs,[]{openPath(core::rootDir()/"game.log");});
    logs->addStretch();
    ui->pageLogLayout->insertLayout(1,logs);
    typeBox=new QComboBox(this);
    ui->modSearchRow->insertWidget(0,typeBox);
    connect(typeBox,&QComboBox::currentIndexChanged,this,[this]{
        modsRequested=false;
        ui->modCategoryBox->setCurrentIndex(0);
        modsContext.clear();
    });
#ifdef CYBER_INTEL_UI
    modReview=button(ui->modInstalledActions,[this]{openCenter(2);});
#else
    modReview=button(ui->modInstalledActions,[this]{reviewMods();});
#endif
    newProfile=button(ui->packInstalledActions,&MainWindow::configureProfile);
    connect(ui->stack,&QStackedWidget::currentChanged,this,[this]{
        auto* page=ui->stack->currentWidget();
        auto* fade=new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(fade);
        auto* anim=new QPropertyAnimation(fade,"opacity",fade);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setDuration(230); anim->setStartValue(.35); anim->setEndValue(1.);
        connect(anim,&QPropertyAnimation::finished,page,[page,fade]{
            if (page->graphicsEffect()==fade) QTimer::singleShot(0,page,[page,fade]{
                if (page->graphicsEffect()==fade) page->setGraphicsEffect(nullptr);
            });
        });
        anim->start();
    });
}

void MainWindow::translateExtras() {
    profileNav->setText(local("Профіль","Profile"));
    refreshStatistics();
    loginBtn->setText(account.name.empty()?local("Увійти · Microsoft","Sign in · Microsoft"):local("Вийти","Sign out"));
    cancelBtn->setText(local("Скасувати","Cancel"));
    modReview->setText(local("Перевірити моди","Check mods"));
    newProfile->setText(local("＋ Своя збірка","＋ New profile"));
    serverBtn->setText(local("Мої сервери","My servers"));
    backupBtn->setText(local("Копія світів","Back up worlds"));
    settingsBtn->setText(local("Вигляд та інтеграції","Appearance & integrations"));
    updateBtn->setText(local("Перевірити оновлення","Check for updates"));
    newsBtn->setText(local("Новини Minecraft ↗","Minecraft news ↗"));
    skinBtn->setText(local("Скіни","Skins"));
    logsBtn->setText(local("Відкрити game.log","Open game.log"));
    skin->setVisible(!skinPath.isEmpty() && skin->load(skinPath));
    {
        QSignalBlocker block(typeBox);
        int idx=typeBox->currentIndex();
        typeBox->clear();
        typeBox->addItem(local("Моди","Mods"),"mod");
        typeBox->addItem(local("Шейдери","Shaders"),"shader");
        typeBox->addItem(local("Ресурспаки","Resource packs"),"resourcepack");
        typeBox->setCurrentIndex(std::max(idx,0));
    }
#ifdef CYBER_INTEL_UI
    translateIntelUi();
#endif
    refreshRecents();
    previousContext.clear();
    modsContext.clear();
}

void MainWindow::refreshStatistics() {
    const auto label=account.active()?QString("Microsoft"):local("Локальний профіль","Local profile");
    profileHeading->setText(ui->nickEdit->text()+"  ·  "+label);
    auto secs=playSeconds+(wasRunning?sessionTimer.elapsed()/1000:0);
    profileSummary->setText(local("Час у грі · %1 год %2 хв     /     Завершені сеанси за профілями",
                                  "Play time · %1 h %2 min     /     Completed sessions by profile")
                                  .arg(secs/3600).arg(secs%3600/60));
    profileList->clear();
    for (auto it=statistics.begin();it!=statistics.end();++it) {
        if (!it.value().is_number_integer()) continue;
        auto id=qs(it.key()).section('/',0,0);
        int index=ui->versionBox->findData(id);
        QString name=index<0?id:ui->versionBox->itemText(index);
        auto loader=static_cast<core::Loader>(qs(it.key()).section('/',1).toInt());
        auto seconds=it.value().get<long long>();
        profileList->addItem(name+"   ·   "+QString::fromLatin1(core::loaderSlug(loader))+
            local("     %1 год %2 хв %3 с","     %1 h %2 min %3 s")
            .arg(qlonglong(seconds/3600)).arg(qlonglong(seconds/60%60)).arg(qlonglong(seconds%60)));
    }
    if (profileList->count()==0)
        profileList->addItem(local("Статистика з’явиться після першої гри.","Your first session will appear here after you play."));
}

void MainWindow::refreshRecents() {
#ifdef CYBER_INTEL_UI
    rebuildRail();
#else
    recentTitle->setText(recent.empty()?local("ОБРАНИЙ ПРОФІЛЬ","SELECTED PROFILE"):local("НЕЩОДАВНІ ПРОФІЛІ","RECENT PROFILES"));
    for (size_t i=0;i<recentButtons.size();++i) {
        auto* btn=recentButtons[i];
        bool available=i<recent.size() && recent[i].is_object();
        btn->setVisible(available);

        if (available) {
            auto name=qs(recent[i].value("name",""));
            btn->setToolTip(name);
            btn->setText(btn->fontMetrics().elidedText(name,Qt::ElideRight,255));
        }

    }
#endif
}

// Read-only Modrinth searches need not block a launch. Installations still do.
bool MainWindow::canStartGame() const {
    return !transferring && sh.state==1 && !extraBusy && !sh.st.busy && !sh.st.gameRunning &&
           (!sh.mods.st.busy || sh.mods.querying) && (!sh.packs.st.busy || sh.packs.querying);
}

bool MainWindow::locked() const {
    return transferring || extraBusy || sh.st.busy || sh.st.gameRunning || sh.mods.st.busy || sh.packs.st.busy;
}

std::string MainWindow::contentType() const {
    return typeBox && typeBox->currentIndex()>=0 ? typeBox->currentData().toString().toStdString() : "mod";
}

void MainWindow::refreshHome() {
    presence->sync(sh.st.gameRunning,discordId);
    const bool busy=sh.st.busy;
    pauseBtn->setVisible(busy);
    cancelBtn->setVisible(busy);
    pauseBtn->setText(core::pauseLaunch?local("Продовжити","Resume"):local("Пауза","Pause"));
    if (busy && core::pauseLaunch) ui->statusLabel->setText(local("Завантаження призупинено","Download paused"));
    if (busy && core::cancelLaunch) ui->statusLabel->setText(local("Скасування…","Cancelling…"));
    if (sh.st.javaMajor>0) ui->chipJava->setText("Java "+QString::number(sh.st.javaMajor));
    for (auto* b:{loginBtn,backupBtn,newProfile,settingsBtn,modReview}) b->setEnabled(!locked());
    modReview->setEnabled(!locked() && currentLoader()!=core::Loader::Vanilla);
    const bool mods=contentType()=="mod";
    modReview->setVisible(mods);
    ui->modToggleButton->setVisible(mods);
#ifndef CYBER_INTEL_UI
    ui->modCategoryBox->setVisible(mods && onlineMods);
#endif
    typeBox->setEnabled(!sh.mods.st.busy);
    ui->versionBox->setEnabled(!transferring && !busy && !extraBusy && !sh.mods.st.busy && !sh.packs.st.busy);
    if (!busy && previousContext!=modsContext) {
        previousContext=modsContext;
        ui->chipJava->setText(i18n::tr(i18n::ChipJava));
        ui->modSearchEdit->setPlaceholderText(local("Назва або посилання Modrinth","Name or Modrinth URL"));
        ui->modResultsCaption->setText(typeBox->currentText().toUpper()+" · MODRINTH");
        ui->modInstalledCaption->setText(local("ВСТАНОВЛЕНО","INSTALLED"));
#ifdef CYBER_INTEL_UI
        reloadInstance();
        return;
#endif
        Target target;
        if (!currentTarget(target)) return;
        std::error_code ec;
        int count=0;
        for (const auto& f:core::fs::directory_iterator(target.dir/"mods",ec))
            if (f.is_regular_file(ec) && f.path().extension()==".jar") ++count;
        auto key=currentVersionId().toStdString()+"/"+std::to_string(int(target.loader));
        homeInfo->setText(local("Активні моди · %1\nЧас у профілі · %2 хв","Active mods · %1\nProfile time · %2 min")
                    .arg(count).arg(qlonglong(statistics.value(key,0LL)/60)));
    }
}

void MainWindow::configureProfile() {
#ifdef CYBER_INTEL_UI
    editInstance(false);
#else
    if (locked()) return;
    Target t;
    if (!currentTarget(t)) return;
    auto title=QInputDialog::getText(this,local("Створити збірку","Create profile"),
                 qs(t.mc+" · "+core::loaderSlug(t.loader))+"\n"+local("Назва","Name")).trimmed();
    if (title.isEmpty()) return;
    try {
        auto slug=core::createProfile(title.left(60).toStdString(),t.mc,t.loader);
        fillVersionBox("pack:"+qs(slug));
        refreshInstalledPacks();
        ui->navPlay->click();
        saveConfig();
    } catch (const std::exception& e) {error(this,QString::fromUtf8(e.what()));}
#endif
}

void MainWindow::backup() {
    Target t;
    if (locked() || !currentTarget(t)) return;
    extraBusy=true;
    sh.st.setText(local("Копіюю світи…","Backing up worlds…").toStdString());
    background(this,[t]{return core::backupWorlds(core::rootDir(),t.dir);},[this](auto dir){
        extraBusy=false;
        sh.st.log(local("Копію створено · ","Backup ready · ").toStdString()+core::u8(dir));
        openPath(dir);
    },[this](QString msg){extraBusy=false;sh.st.setText(msg.toStdString());error(this,msg);});
}

void MainWindow::reviewMods(bool automatic) {
    Target t;
    if (locked() || !currentTarget(t) || t.loader==core::Loader::Vanilla) return;
    auto fail=[this,automatic](QString msg){extraBusy=false;sh.mods.st.setText(msg.toStdString());if (!automatic) error(this,msg);};
    extraBusy=true;
    sh.mods.st.setText(local("Перевіряю моди…","Checking mods…").toStdString());
    background(this,[t]{return core::reviewMods(t.dir/"mods",t.mc,t.loader);},
        [this,fail,automatic](const core::ModReview& report){
            extraBusy=false;
            auto summary=local("Розпізнано %1 з %2. Оновлень · %3","Recognized %1 of %2. Updates · %3")
                .arg(qulonglong(report.known)).arg(qulonglong(report.total)).arg(qulonglong(report.changes.size()));
            sh.mods.st.setText(summary.toStdString());
            auto message=summary+"\n"+qs(report.issues);
            if (automatic && (report.changes.empty() || !report.issues.empty() || report.known!=report.total)) {
                if (!report.issues.empty()) sh.st.log(report.issues);
                return;
            }
            if (report.changes.empty()) { QMessageBox::information(this,"Modrinth",message); return; }
            for (const auto& c:report.changes) message+="\n"+qs(core::u8(c.newFile.filename()));
            message+=local("\nЗберегти старі файли й оновити?","\nBack up old files and update?");
            if (!automatic && QMessageBox::question(this,"Modrinth",message,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            if (locked()) return;
            extraBusy=true;
            background(this,[changes=report.changes]{
                auto dir=core::uniqueBackup(core::rootDir(),"mods");
                core::applyModChanges(changes,dir);
                return dir;
            },[this](auto dir){
                extraBusy=false;sh.installedDirty=true;
                sh.mods.st.setText(local("Моди оновлено","Mods updated").toStdString());
                sh.st.log("Backup · "+core::u8(dir));
            },fail);
        },fail);
}

void MainWindow::diagnose() {
    auto path=core::rootDir()/"game.log";
    auto log=core::logTail(path);
    auto hint=core::advice(core::classify(log),i18n::lang()==i18n::Lang::En);
    sh.st.log(hint);
    auto project=core::missingProject(log);
    QMessageBox box(QMessageBox::Warning,"Minecraft",qs(hint),QMessageBox::Close,this);
    auto* view=box.addButton(local("Журнал","Open log"),QMessageBox::ActionRole);
    QPushButton* fix=nullptr;
    if (!project.empty() && runningTarget.loader==core::Loader::Fabric)
        fix=box.addButton(local("Встановити ","Install ")+(project=="P7dR8mSH"?"Fabric API":"Cloth Config"),QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton()==view) openPath(path);
    if (fix && box.clickedButton()==fix && !locked()) {
        installProject(project,runningTarget,"mod");
        ui->navMods->click();
    }
}
