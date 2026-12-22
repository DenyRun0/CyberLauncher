#include "view.h"
#include "skinview.h"
#include <QScreen>
#include <QVariantAnimation>
#include <QFile>
using namespace desktopui;
using namespace extras;

namespace {
// The Designer widgets keep their signal connections. Only their layout changes.
void unpack(QLayout* layout) {
    while(auto* item=layout->takeAt(0)) {
        if(item->layout()) unpack(item->layout());
        delete item;
    }
}
QLabel* label(QString id,QString text={}) {
    auto* result=new QLabel(text);
    result->setObjectName(id);
    result->setTextFormat(Qt::PlainText);
    return result;
}
QLabel* picture(QPixmap source) {
    auto* icon=new QLabel;
    icon->setPixmap(source);
    return icon;
}
QFrame* rule() {
    auto* line=new QFrame;
    line->setObjectName("separator");
    line->setFixedHeight(1);
    return line;
}
void compact(QLabel* text) {
    text->setMinimumWidth(0);
    text->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
}
void flat(QPushButton* button, Mark mark) {
    button->setProperty("flatAction",true);
    button->setIcon(QIcon(glyph(mark,17)));
    button->setIconSize({17,17});
}
QToolButton* tool(Mark mark) {
    auto* button=new QToolButton;
    button->setFixedSize(39,39);
    button->setIcon(QIcon(glyph(mark,21)));
    button->setIconSize({21,21});
    return button;
}
}

void MainWindow::setupIntelUi() {
    desktop=new IntelView(this);
    auto* d=desktop;
    auto* layout=ui->pagePlayLayout;
    unpack(layout);
    unpack(ui->sidebarLayout);
    ui->cardVersion->hide();
    ui->cardLoader->hide();
    for(auto* widget:{ui->nickCaption,ui->chipVersion}) widget->hide();
    ui->sidebar->setFixedWidth(76);
    auto* rail=ui->sidebarLayout;
    rail->setContentsMargins(8,9,8,9);
    rail->setSpacing(6);
    ui->logoLabel->setPixmap(QPixmap(":/logo.png").scaled(84,84,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    ui->logoLabel->setScaledContents(true);
    rail->addWidget(ui->logoLabel,0,Qt::AlignHCenter);
    rail->addSpacing(6);rail->addWidget(rule());rail->addSpacing(6);
    auto nav=[&](QToolButton* button,Mark mark) {
        d->navigation.append(button);
        QIcon icon(glyph(mark,23,QColor("#a8b9ce")));
        icon.addPixmap(glyph(mark,23,QColor("#6af0ce")),QIcon::Normal,QIcon::On);
        button->setIcon(icon);button->setIconSize({23,23});
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setFixedSize(48,46);
        rail->addWidget(button,0,Qt::AlignHCenter);
    };
    nav(ui->navPlay,Home);nav(ui->navMods,Puzzle);nav(ui->navPacks,Layers);
    d->navWorlds=new QToolButton(ui->sidebar);
    d->navWorlds->setObjectName("navWorlds");
    d->navWorlds->setAutoExclusive(true);
    d->navWorlds->setCheckable(true);
    nav(d->navWorlds,World);
    d->add=tool(Add);
    d->add->setObjectName("addInstance");
    d->add->setFixedSize(46,39);
    rail->addWidget(d->add,0,Qt::AlignHCenter);
    connect(d->add,&QToolButton::clicked,this,&MainWindow::configureProfile);
    d->rail=new QScrollArea;
    d->rail->setFrameShape(QFrame::NoFrame);
    d->rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d->rail->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    d->rail->setWidgetResizable(true);
    auto* columnHost=new QWidget;
    d->tiles=new QVBoxLayout(columnHost);
    d->tiles->setContentsMargins(0,0,0,0);
    d->tiles->setSpacing(5);
    d->rail->setWidget(columnHost);
    columnHost->setAutoFillBackground(false);
    d->rail->viewport()->setAutoFillBackground(false);
    rail->addWidget(d->rail,1);
    rail->addWidget(rule());
    nav(profileNav,User);nav(ui->navLog,Console);nav(ui->navSettings,Settings);
    ui->navPlay->setChecked(true);

    // Persistent account controls and shortcuts above the page stack.
    ui->rootLayout->removeWidget(ui->stack);
    auto* shell=new QVBoxLayout;
    shell->setSpacing(0);
    ui->rootLayout->addLayout(shell,1);
    auto* bar=new QFrame;
    bar->setObjectName("bar");bar->setFixedHeight(54);
    auto* top=new QHBoxLayout(bar);
    top->setContentsMargins(14,6,14,6);top->setSpacing(5);
    d->fold=tool(MenuLines);
    d->fold->setObjectName("toggleSidebar");
    top->addWidget(d->fold);
    connect(d->fold,&QToolButton::clicked,this,[this]{expanded=desktop->sidebarWidth!=184;syncSidebar(true);saveConfig();});
    d->back=tool(Back);
    connect(d->back,&QToolButton::clicked,ui->navPlay,&QToolButton::click);
    top->addWidget(d->back);
    top->addWidget(label("brand","CyberLauncher"));
    bar->setToolTip(QString::fromLatin1(core::launcherVersion));
    top->addStretch();
    d->tasks=actionButton("tasks",Save);
    flat(d->tasks,Save);
    d->tasks->setMinimumWidth(144);
    top->addWidget(d->tasks);
    connect(d->tasks,&QPushButton::clicked,this,[this]{openCenter(0);});
    top->addWidget(d->saved=actionButton("favorites",Heart));
    top->addWidget(d->bell=actionButton("notifications",Bell));
    for (auto* b:{d->bell,d->saved}) { b->setFixedSize(36,34); b->setIconSize({19,19}); }
    connect(d->bell,&QPushButton::clicked,this,[this]{openCenter(4);});
    connect(d->saved,&QPushButton::clicked,this,[this]{openCenter(1);});
    flat(newsBtn,News);flat(serverBtn,Server);
    top->addWidget(newsBtn);top->addWidget(serverBtn);top->addSpacing(8);
    ui->nickEdit->setFixedWidth(122);
    ui->nickEdit->addAction(QIcon(glyph(User,16)),QLineEdit::LeadingPosition);
    top->addWidget(ui->nickEdit);
    top->addWidget(loginBtn);
    shell->addWidget(bar);shell->addWidget(ui->stack,1);

    layout->setContentsMargins(20,16,20,14);
    layout->setSpacing(12);
    auto* scene=d->landscape=new Landscape;
    scene->setObjectName("instanceCover");
    layout->addWidget(scene,1);
    auto* inner=new QHBoxLayout(scene);
    inner->setContentsMargins(32,18,22,18);
    auto* panel=new QVBoxLayout;
    panel->setSpacing(16);
    inner->addLayout(panel,6);
    panel->addStretch(2);
    auto* hero=new QHBoxLayout;hero->setSpacing(14);
    d->banner=picture(tile(64));
    hero->addWidget(d->banner);
    auto* title=new QVBoxLayout;title->setSpacing(1);
    d->edition=label("eyebrow","JAVA EDITION");
    title->addWidget(d->edition);
    compact(ui->heroTitle);
    title->addWidget(ui->heroTitle);
    hero->addLayout(title,1);
    d->folder=tool(Folder);d->prefs=tool(Sliders);
    d->manage=actionButton("manageInstance",Layers);
    flat(d->manage,Layers);
    auto* utilities=new QHBoxLayout;
    utilities->addWidget(d->manage);
    connect(d->manage,&QPushButton::clicked,this,[this]{openLibrary(1,false);});
    d->coverEdit=tool(Brush);
    d->coverEdit->setObjectName("editArtwork");
    connect(d->coverEdit,&QToolButton::clicked,this,&MainWindow::editCover);
    utilities->addWidget(d->folder);utilities->addWidget(d->coverEdit);utilities->addWidget(d->prefs);
    connect(d->folder,&QToolButton::clicked,this,[this]{openInstanceFolder({});});
    connect(d->prefs,&QToolButton::clicked,this,[this]{
        if (currentVersionId().startsWith("pack:")) editInstance(true);
        else ui->navSettings->click();
    });
    panel->addLayout(hero);

    auto* heroControls=new QHBoxLayout;
    heroControls->setSpacing(15);
    auto chooser=[&](QLabel* name,QComboBox* box,int stretch) {
        auto* column=new QVBoxLayout;
        column->setSpacing(5);
        box->setMinimumContentsLength(7);
        box->setMinimumWidth(116);
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        box->setFixedHeight(39);
        name->setBuddy(box);
        column->addWidget(name);column->addWidget(box);
        heroControls->addLayout(column,stretch);
    };
    chooser(ui->versionCaption,ui->versionBox,5);
    chooser(ui->loaderCaption,ui->loaderBox,4);
    panel->addLayout(heroControls);
    auto* metrics=new QHBoxLayout;
    metrics->setSpacing(20);
    auto metric=[&](Mark mark,QLabel*& caption,QLabel* value,int stretch) {
        auto* row=new QHBoxLayout;row->setSpacing(9);
        row->addWidget(picture(glyph(mark,21,QColor("#a8bccf"))));
        auto* info=new QVBoxLayout;
        info->setSpacing(4);
        caption=label("detail");
        compact(value);
        info->addStretch();info->addWidget(caption);info->addWidget(value);info->addStretch();
        row->addLayout(info,1);
        metrics->addLayout(row,stretch);
    };
    metric(Clock,d->timeHeading,ui->chipPlaytime,3);
    metric(History,d->lastHeading,ui->chipLast,4);
    panel->addLayout(metrics);
    ui->playButton->setIcon(QIcon(glyph(Play,22,QColor("#102319"))));
    ui->playButton->setIconSize({22,22});
    auto* launch=new QHBoxLayout;
    launch->setSpacing(2);
    ui->playButton->setMinimumWidth(152);
    ui->playButton->setFixedHeight(54);
    launch->addWidget(ui->playButton,1);
    d->options=tool(Down);
    d->options->setFixedSize(38,54);
    d->options->setObjectName("launchOptions");
    d->options->setIcon(QIcon(glyph(Down,18,QColor("#0a2519"))));
    launch->addWidget(d->options);
    launch->addSpacing(12);
    d->fix=actionButton("cyberFix",Shield);
    d->fix->setText("CyberFix");
    d->fix->setFixedHeight(54);
    d->fix->setIconSize({20,20});
    connect(d->fix,&QPushButton::clicked,this,&MainWindow::cyberFix);
    launch->addWidget(d->fix);
    panel->addLayout(launch);
    panel->addStretch(2);
    inner->addStretch(1);
    auto* right=new QVBoxLayout;
    right->setSpacing(0);
    inner->addLayout(right,4);
    right->addLayout(utilities);
    d->model=new SkinView(scene);
    d->model->setObjectName("homeSkin");
    right->addWidget(d->model,1);
    auto* change=actionButton("switchSkin",User);
    right->addWidget(change,0,Qt::AlignHCenter);
    connect(change,&QPushButton::clicked,this,&MainWindow::skinGallery);
    connect(d->options,&QToolButton::clicked,this,[this,d]{
        QMenu menu(this);
        if (!d->lastWorld.isEmpty()) {
            auto name=d->lastWorld;
            auto* latest=menu.addAction(local("Останній світ · ","Latest save · ")+name.left(40),this,[this,name] {
                if (QMessageBox::question(this,"Quick Play",
                    local("Запустити останній збережений світ «%1»?","Launch most recently saved world “%1”?").arg(name),
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) launchGame(name);
            });
            latest->setEnabled(canStartGame() && !ui->nickEdit->text().isEmpty());
        }
        menu.addAction(d->navWorlds->toolTip(),d->navWorlds,&QToolButton::click);
        menu.addAction(serverBtn->text(),serverBtn,&QPushButton::click);
        menu.addSeparator();
        menu.addAction(d->add->toolTip(),d->add,&QToolButton::click)->setEnabled(d->add->isEnabled());
        menu.addAction(d->prefs->toolTip(),d->prefs,&QToolButton::click)->setEnabled(d->prefs->isEnabled());
        if (currentVersionId().startsWith("pack:"))
            menu.addAction(local("Графіка збірки","Instance graphics"),this,&MainWindow::graphicsOptions)->setEnabled(!locked());
        menu.addAction(local("Порівняти збірки","Compare instances"),this,&MainWindow::comparePacks);
        menu.addAction(local("Історія модів","Mod history"),this,&MainWindow::showHistory)->setEnabled(!locked());
        menu.addAction(ui->navLog->toolTip(),ui->navLog,&QToolButton::click);
        menu.exec(d->options->mapToGlobal(QPoint(d->options->width()-menu.sizeHint().width(),56)));
    });


    auto* grid=new QGridLayout;
    grid->setHorizontalSpacing(13);grid->setVerticalSpacing(13);
    auto card=[&](const char* name,Mark mark,const char* tint,int row,int col) {
        auto* b=new LibraryCard(mark,QColor(tint));
        b->setObjectName(name);grid->addWidget(b,row,col);
        return b;
    };
    d->mods=card("modsCard",Puzzle,"#61e3c4",0,0);
    d->resources=card("resourcesCard",Brush,"#bc9aff",0,1);
    d->saves=card("savesCard",World,"#79c3ff",0,2);
    d->shaders=card("shadersCard",Sun,"#ffc274",0,3);
    d->gallery=new Gallery;
    d->gallery->folder->setObjectName("screenshotsFolder");
    d->album=new QDialog(this);
    d->album->resize(860,516);
    (new QVBoxLayout(d->album))->addWidget(d->gallery);
    for(int i=0;i<4;++i) grid->setColumnStretch(i,1);
    for(auto* b:{d->mods,d->saves,d->resources,d->shaders}) b->setFixedHeight(104);
    layout->addLayout(grid);
    auto browse=[this](QPushButton* b,const QString& type) {
        connect(b,&QPushButton::clicked,this,[this,type] {
            if(sh.mods.st.busy) return;
            openLibrary(type=="mod"?0:type=="resourcepack"?2:3,false);
        });
    };
    browse(d->mods,"mod");browse(d->resources,"resourcepack");browse(d->shaders,"shader");
    setupWorlds();
    connect(d->gallery->folder,&QPushButton::clicked,this,[this]{openInstanceFolder("screenshots");});
    d->debounce.setSingleShot(true);
    d->debounce.setInterval(350);
    connect(&d->watcher,&QFileSystemWatcher::directoryChanged,this,[d]{d->debounce.start();});
    connect(&d->debounce,&QTimer::timeout,this,[this]{
        reloadInstance();
        if (ui->stack->currentIndex()==1 && !onlineMods) refreshInstalledList();
        else refreshModIndex();
    });
    connect(ui->stack,&QStackedWidget::currentChanged,this,[this](int index){
        update();
        if(index==0) reloadInstance();
        if(index==1 && onlineMods) refreshModIndex();
        desktop->back->setVisible(index!=0);
    });
    auto* tray=new QFrame;tray->setObjectName("tray");
    auto* shortcuts=new QHBoxLayout(tray);
    shortcuts->setContentsMargins(15,8,12,8);shortcuts->setSpacing(9);
    shortcuts->addWidget(picture(glyph(Chip,19,QColor("#92abbf"))));
    d->ram=label("metric");
    d->ram->setMinimumWidth(102);
    shortcuts->addWidget(d->ram);shortcuts->addSpacing(10);shortcuts->addWidget(ui->chipJava);
    shortcuts->addStretch();
    d->shots=actionButton("openAlbum",Camera);
    connect(d->shots,&QPushButton::clicked,this,[d]{d->album->open();});
    shortcuts->addWidget(d->shots);
    d->updateMods=actionButton("updatesShortcut",Refresh);
    connect(d->updateMods,&QPushButton::clicked,this,[this]{openCenter(2);});
    shortcuts->addWidget(d->updateMods);
    d->exchange=actionButton("exchange",Layers);
    connect(d->exchange,&QPushButton::clicked,this,[this]{openCenter(3);});
    shortcuts->addWidget(d->exchange);
    flat(backupBtn,Save);
    shortcuts->addWidget(backupBtn);
    layout->addWidget(tray);
    ui->progressBar->setFixedHeight(6);
    layout->addWidget(ui->progressBar);
    auto* controls=new QHBoxLayout;
    compact(ui->statusLabel);
    controls->addWidget(ui->statusLabel,1);
    cancelBtn->setObjectName("cancelLaunch");
    controls->addWidget(pauseBtn);controls->addWidget(cancelBtn);
    layout->addLayout(controls);

    auto* stats=qobject_cast<QVBoxLayout*>(ui->stack->widget(5)->layout());
    stats->removeWidget(profileList);
    auto* body=new QHBoxLayout;
    body->addWidget(profileList,3);
    auto* model=new QFrame;
    model->setProperty("class","card");
    auto* column=new QVBoxLayout(model);
    column->setContentsMargins(18,18,18,18);
    auto* avatar=d->avatar=picture(tile(96,178));
    avatar->setObjectName("emptySkin");avatar->setAlignment(Qt::AlignCenter);
    column->addWidget(avatar,1);column->addWidget(skin,1);column->addWidget(skinBtn);
    body->addWidget(model,1);stats->addLayout(body,1);
    connect(skinBtn,&QPushButton::clicked,this,[this,avatar]{avatar->setVisible(skin->isHidden());});
    for(auto* page:{ui->pageModsLayout,ui->pagePacksLayout,ui->pageSettingsLayout,ui->pageLogLayout,stats}) {
        page->setContentsMargins(26,17,26,17);page->setSpacing(10);
    }
    for(auto* frame:{ui->cardModResults,ui->cardModInstalled,ui->cardPackResults,ui->cardPackInstalled,
            ui->cardRam,ui->cardVersions,ui->cardLanguage,ui->cardFiles,ui->cardRecent}) {
        frame->layout()->setContentsMargins(14,11,14,11);frame->layout()->setSpacing(8);
    }
    for(auto* field:{ui->modStatusLabel,ui->packStatusLabel,ui->modsHint,ui->logPreview,ui->pathLabel})
        compact(field);
    setupLibrary();
    setupPreferences();
    setupCenter();
    setAcceptDrops(true);
    d->back->hide();
    ui->logPreview->setMaximumHeight(108);
    ui->refreshButton->setIcon(QIcon(glyph(Refresh,16)));
    ui->openFolderButton->setIcon(QIcon(glyph(Folder,16)));
    settingsBtn->setIcon(QIcon(glyph(Sliders,16)));updateBtn->setIcon(QIcon(glyph(Refresh,16)));
    for(auto* box:findChildren<QComboBox*>()) new Chevron(box);
    for(auto* b:findChildren<QAbstractButton*>()) b->setCursor(Qt::PointingHandCursor);
    int key=0;
    for(auto* button:{ui->navPlay,ui->navMods,ui->navPacks,profileNav,ui->navLog,ui->navSettings,d->navWorlds}) {
        auto* shortcut=new QShortcut(QKeySequence(QString("Ctrl+%1").arg(++key)),this);
        connect(shortcut,&QShortcut::activated,button,&QToolButton::click);
    }
    QFile theme(":/intel/theme.qss");
    if(theme.open(QIODevice::ReadOnly)) baseStyle=QString::fromUtf8(theme.readAll());
    setAccent(accent);
    setMinimumSize(960,640);
    resize(QSize(1180,756).boundedTo(screen()->availableGeometry().size()-QSize(32,58)).expandedTo(minimumSize()));
}

void MainWindow::translateIntelUi() {
    auto* d=desktop;
    ui->navPlay->setToolTip(local("Головна","Home"));
    ui->navMods->setToolTip(local("Моди","Mods"));
    ui->navPacks->setToolTip(local("Модпаки","Modpacks"));
    profileNav->setToolTip(profileNav->text());
    ui->nickEdit->setAccessibleName(ui->nickCaption->text());
    ui->nickEdit->setPlaceholderText(local("Нікнейм","Nickname"));
    ui->nickEdit->setToolTip(local("Нікнейм гравця","Player name"));
    d->add->setToolTip(local("Нова збірка","New instance"));
    d->folder->setToolTip(local("Відкрити папку профілю","Open instance folder"));
    d->tasks->setText(local("Журнал","Log"));
    d->back->setToolTip(local("На головну","Home"));
    d->manage->setText(local("Мої збірки","Instances"));
    d->options->setToolTip(local("Дії зі збіркою","Instance actions"));
    translateLibrary();
    translateCenter();
    translatePreferences();
    for(auto* tool:ui->central->findChildren<QToolButton*>()) tool->setAccessibleName(tool->toolTip());
    ui->versionCaption->setText(local("ВЕРСІЯ ГРИ","GAME VERSION"));
    d->timeHeading->setText(local("Час у грі","Playtime"));
    d->lastHeading->setText(local("Остання гра","Last played"));
    d->mods->labels(local("Моди","Mods"),local("Керувати модами","Manage mods"));
    d->resources->labels(local("Ресурспаки","Resource packs"),local("Керувати ресурсами","Manage packs"));
    d->saves->labels(local("Світи","Worlds"),local("Мої світи","Manage saves"));
    d->shaders->labels(local("Шейдери","Shaders"),local("Керувати шейдерами","Manage shaders"));
    d->gallery->translate();
    d->shots->setText(local("Скриншоти","Screenshots"));
    d->album->setWindowTitle(d->shots->text());
    d->updateMods->setText(local("Оновлення","Updates"));
    d->exchange->setText(local("Імпорт і експорт","Import & export"));
    d->fix->setToolTip(local("Перевірити моди та відновити залежності","Check mods and repair dependencies"));
    d->model->setToolTip(local("Потягни, щоб обертати","Drag to rotate"));
    d->coverEdit->setToolTip(local("Обкладинка, іконка й папка","Cover, icon and group"));
    d->landscape->findChild<QPushButton*>("switchSkin")->setText(local("Змінити скін","Change skin"));
    updateModel();
    translateAppearance();
    syncSidebar();
    refreshCover();
    ui->logView->setPlaceholderText(local("Тут з’являться події запуску Minecraft.","Minecraft launch events will appear here."));
    newsBtn->setToolTip(local("Новини Minecraft","Minecraft news"));
    newsBtn->setAccessibleName(newsBtn->toolTip());
    newsBtn->setText({});
    newsBtn->setFixedSize(34,34);
    skinBtn->setText(local("Галерея скінів","Skin gallery"));
    d->avatar->setVisible(skin->isHidden());
    for(int i=0;i<2;++i) {
        ui->loaderBox->setItemData(i,i18n::tr(i==0?i18n::LoaderVanilla:i18n::LoaderFabric),Qt::ToolTipRole);
        ui->loaderBox->setItemText(i,i==0?"Vanilla":"Fabric");
    }
    for(auto* b:{d->mods,d->saves,d->shaders,d->resources}) b->describe("…");
}

void MainWindow::openInstanceFolder(const QString& subdir) {
    Target t;
    if(!currentTarget(t)) return;
    const auto path=subdir.isEmpty()?t.dir:t.dir/subdir.toStdString();
    std::error_code ec;
    core::fs::create_directories(path,ec);
    if(ec || !QDesktopServices::openUrl(QUrl::fromLocalFile(qs(core::u8(path)))))
        error(this,local("Не вдалося відкрити папку.","Could not open folder."));
}

namespace {
struct Snapshot {
    QStringList paths, images, modNames, worldsList, shaderNames, packNames;
    QString latest;
    QDateTime stamp;
    int mods=0, worlds=0, shaders=0, packs=0;
};
Snapshot inspectInstance(const QString& root) {
    Snapshot result;
    QDir instance(root);
    if(!instance.exists()) return result;
    result.paths.append(root);
    for(const QString name:{"mods","resourcepacks","shaderpacks","saves","screenshots"}) {
        QDir dir(instance.filePath(name));
        if(!dir.exists()) continue;
        result.paths.append(dir.absolutePath());
        const auto files=QDir::Files|QDir::NoSymLinks;
        if(name=="mods") {
            const auto all=dir.entryList({"*.jar"},files);
            result.mods=int(all.size());
            result.modNames=all.mid(0,8);
        }
        else if(name=="saves") {
            for(const auto& folder:dir.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))
                if (QFileInfo f(dir.filePath(folder+"/level.dat")); f.isFile() && !f.isSymLink()) {
                    if (result.latest.isEmpty() || result.stamp<f.lastModified()) {
                        result.latest=folder;result.stamp=f.lastModified();
                    }
                    ++result.worlds;
                    if (result.worlds<=8) result.worldsList.append(folder);
                }
        } else if(name=="screenshots") {
            for(const auto& file:dir.entryList({"*.png","*.jpg","*.jpeg"},files,QDir::Time))
                result.images.append(dir.filePath(file));
        } else {
            const auto all=dir.entryList({"*.zip"},files)+dir.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
            if(name=="shaderpacks") {result.shaders=int(all.size());result.shaderNames=all.mid(0,8);}
            else {result.packs=int(all.size());result.packNames=all.mid(0,8);}
        }
    }
    return result;
}
}

void MainWindow::reloadInstance() {
    auto* d=desktop;
    const auto ticket=++d->revision;
    Target t;
    const auto path=currentTarget(t)?qs(core::u8(t.dir)):QString();
    if(d->root!=path) {
        d->root=path;d->lastWorld.clear();
        d->gallery->setShots({});
        for(auto* b:{d->mods,d->saves,d->shaders,d->resources}) b->describe("…");
    }
    const auto watched=d->watcher.directories();
    if(!watched.empty()) d->watcher.removePaths(watched);
    if(path.isEmpty()) return;
    background(this,[path]{return inspectInstance(path);},[d,ticket](const Snapshot& snapshot){
        if(ticket!=d->revision) return;
        if(!snapshot.paths.isEmpty()) d->watcher.addPaths(snapshot.paths);
        d->mods->describe(local("Увімкнено · %1","Enabled · %1").arg(snapshot.mods),snapshot.modNames);
        d->resources->describe(local("Встановлено · %1","Installed · %1").arg(snapshot.packs),snapshot.packNames);
        d->shaders->describe(local("Встановлено · %1","Installed · %1").arg(snapshot.shaders),snapshot.shaderNames);
        d->saves->describe(local("Збережено · %1","Saved · %1").arg(snapshot.worlds),snapshot.worldsList);
        d->lastWorld=snapshot.latest;
        d->gallery->setShots(snapshot.images);
    },[](const QString&){});
}

void MainWindow::refreshIntelUi() {
    auto* d=desktop;
    const bool ready=!currentVersionId().isEmpty();
    const bool idle=ready&&!locked();
    d->add->setEnabled(idle);
    const auto id=currentVersionId();
    if (ready && !id.startsWith("pack:")) {
        d->lastQuickVersion=id;
        d->lastQuickLoader=int(currentLoader());
    }
    if (d->active!=id) {
        d->active=id;
        refreshCover();
        for (auto* b:d->rail->findChildren<QToolButton*>()) {
            auto key=b->property("instance").toString();
            const bool selected=key==id || (!key.startsWith("pack:") && !id.startsWith("pack:"));
            if (selected && !id.startsWith("pack:")) b->setProperty("instance",id);
            b->setChecked(selected);
            if (selected) d->rail->ensureWidgetVisible(b);
            if (selected && !id.startsWith("pack:")) {
                b->setToolTip("Minecraft "+id);
                b->setAccessibleName(b->toolTip());
                b->setText(b->fontMetrics().elidedText(id,Qt::ElideRight,104));
            }
        }
    }
    d->rail->setEnabled(idle);
    d->fix->setEnabled(idle);
    d->coverEdit->setEnabled(idle);
    d->editArt->setEnabled(idle);
    d->shots->setEnabled(ready);
    d->updateMods->setEnabled(idle && currentLoader()!=core::Loader::Vanilla);
    d->edition->setText(id.startsWith("pack:")?"MINECRAFT   /   "+ui->versionBox->currentData(Qt::UserRole+3).toString():"JAVA EDITION");
    d->prefs->setToolTip(id.startsWith("pack:")?local("Змінити збірку","Edit instance"):ui->navSettings->text());
    d->prefs->setEnabled(ready && (!id.startsWith("pack:") || idle));
    refreshCenter();
    d->navWorlds->setEnabled(ready);
    d->backupWorlds->setEnabled(idle && d->worlds->count());
    const bool world=d->worlds->currentItem() && !d->worlds->currentItem()->isHidden();
    d->playWorld->setEnabled(world && ready && canStartGame() && !ui->nickEdit->text().isEmpty());
    d->openWorld->setEnabled(world);
    ui->snapshotsCheck->setEnabled(!locked());
    ui->refreshButton->setEnabled(!locked() && sh.state!=0);
    refreshLibrary();
    for(auto* b:{d->mods,d->resources,d->shaders}) b->setEnabled(ready&&!sh.mods.st.busy);
    d->folder->setEnabled(ready);
    d->gallery->folder->setEnabled(ready);
    d->saves->setEnabled(ready);
    backupBtn->setEnabled(idle);
    d->ram->setText(local("Пам’ять · %1 ГБ","Memory · %1 GB").arg(instanceRam()));
    ui->versionBox->setToolTip(ui->versionBox->currentText());
    d->options->setEnabled(ready);
    const auto key=id.toStdString()+"/"+std::to_string(int(currentLoader()));
    auto number=[&key](const core::json& table) {
        const auto it=table.find(key);
        return it!=table.end() && it->is_number_integer()?it->get<qint64>():qint64(0);
    };
    auto seconds=number(statistics);
    if (wasRunning && runningId==id && runningLoader==int(currentLoader())) seconds+=sessionTimer.elapsed()/1000;
    ui->chipPlaytime->setText(local("%1 год %2 хв","%1 h %2 min").arg(qlonglong(seconds/3600)).arg(qlonglong(seconds/60%60)));
    const auto stamp=number(lastSessions);
    const bool playing=wasRunning && runningId==id && runningLoader==int(currentLoader());
    auto last=stamp>0?QDateTime::fromSecsSinceEpoch(stamp).toString("dd.MM.yyyy HH:mm"):local("Ще не грав","Never");
    if (playing) last=local("Зараз","Now");
    ui->chipLast->setToolTip(last);
    ui->chipLast->setText(stamp>0 && !playing?last.left(10):last);
    ui->progressBar->setVisible(sh.st.busy);
    ui->packProgress->setVisible(sh.packs.st.busy);
    if(!ready && sh.state==0) ui->statusLabel->setText(local("Завантажую версії…","Loading versions…"));
    if(ready && ui->nickEdit->text().trimmed().isEmpty()) ui->statusLabel->setText(local("Введи нікнейм угорі.","Enter a nickname above."));
    for(auto* text:{ui->statusLabel,ui->modStatusLabel,ui->packStatusLabel}) {
        const auto full=text->text();
        text->setToolTip(full);
        if(text->isVisible()) text->setText(text->fontMetrics().elidedText(full,Qt::ElideRight,std::max(70,text->width())));
    }
    ui->statusLabel->setVisible(sh.st.busy||!ui->statusLabel->text().isEmpty());
    if (!ready && sh.state==2) ui->statusLabel->show();
    if(sh.st.gameRunning!=d->wasPlaying) {
        d->wasPlaying=sh.st.gameRunning;
        reloadInstance();
    }
}
