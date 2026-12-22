#include "view.h"
#include <QFile>
#include <QFileInfo>

using namespace extras;
using namespace desktopui;

void MainWindow::setupLibrary() {
    auto* d=desktop;
    setupDiscover(false);
    setupDiscover(true);
    for (auto* list:{ui->installedPacks,ui->installedList,ui->packModsList}) {
        list->setMaximumHeight(QWIDGETSIZE_MAX);
        list->setMinimumHeight(96);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list->setTextElideMode(Qt::ElideMiddle);
    }
    typeBox->setObjectName("contentType");
    ui->packProgress->setFixedHeight(6);
    ui->packProgress->hide();
    ui->packPreviewTitle->setMaximumHeight(68);
    ui->packPreviewNote->setMaximumHeight(78);
    d->modFilter=new QLineEdit;
    d->modFilter->setObjectName("localFilter");
    d->modFilter->setClearButtonEnabled(true);
    d->modFilter->addAction(QIcon(glyph(Search,16)),QLineEdit::LeadingPosition);
    d->enabledFilter=new QComboBox;
    d->enabledFilter->addItems({"","",""});
    d->modFolder=actionButton("openAddons",Folder);
    d->importFiles=actionButton("importFiles",Add);
    d->switchLoader=actionButton("useFabric",Puzzle);
    auto* filters=new QHBoxLayout;
    filters->addWidget(d->modFilter,1);
    filters->addWidget(d->enabledFilter);
    filters->addWidget(d->switchLoader);
    filters->addWidget(d->modFolder);
    filters->addWidget(d->importFiles);
    ui->cardModInstalledLayout->insertLayout(0,filters);
    ui->modInstalledCaption->hide();
    ui->cardModInstalledLayout->insertWidget(1,d->localHint=caption("detail"),1,Qt::AlignCenter);
    ui->modInstalledActions->insertWidget(0,d->localStatus=caption("detail"),1);
    fitText(d->localStatus);
    connect(d->switchLoader,&QPushButton::clicked,this,[this]{
        if (locked() || currentLoader()!=core::Loader::Vanilla) return;
        if (currentVersionId().startsWith("pack:")) configureProfile();
        else ui->loaderBox->setCurrentIndex(int(core::Loader::Fabric));
    });
    connect(d->modFolder,&QPushButton::clicked,this,[this]{openInstanceFolder(qs(core::contentFolder(contentType())));});
    connect(d->importFiles,&QPushButton::clicked,this,[this]{fileImport();});
    connect(d->modFilter,&QLineEdit::textChanged,this,&MainWindow::filterLocal);
    connect(d->enabledFilter,&QComboBox::currentIndexChanged,this,&MainWindow::filterLocal);
    connect(typeBox,&QComboBox::currentIndexChanged,this,[this,d]{
        d->modBrowser.setType(qs(contentType()));
        d->modFilter->clear();
        d->enabledFilter->setCurrentIndex(0);
        ui->modSearchEdit->clear();
        modsRequested=false;
        ui->installedList->clear();
        ui->modResults->clear();
        sh.mods.st.setText({});
    });
    connect(ui->installedList,&QListWidget::itemDoubleClicked,this,[this]{
        if (contentType()=="mod") on_modToggleButton_clicked();
    });
    ui->installedPacks->setIconSize({48,48});
    d->usePack=actionButton("usePack",Arrow);
    ui->packInstalledActions->addWidget(d->usePack);
    d->sharing=actionButton("bundleShare",Save);
    ui->packInstalledActions->insertWidget(0,d->sharing);
    connect(d->sharing,&QPushButton::clicked,this,[this]{openCenter(3);});
    auto open=[this]{
        if (auto* row=ui->installedPacks->currentItem())
            activateInstance("pack:"+row->data(Qt::UserRole).toString());
    };
    connect(d->usePack,&QPushButton::clicked,this,open);
    connect(ui->installedPacks,&QListWidget::itemDoubleClicked,this,open);
    d->packHint=caption("detail");
    d->packHint->setAlignment(Qt::AlignCenter);
    ui->cardPackInstalledLayout->insertWidget(1,d->packHint,1);
    auto* timer=new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(440);
    for (auto* search:{ui->modSearchEdit,ui->packSearchEdit}) {
        search->setClearButtonEnabled(true);
        connect(search,&QLineEdit::textEdited,timer,[timer]{timer->start();});
        connect(search,&QLineEdit::returnPressed,timer,&QTimer::stop);
    }
    for (auto* button:{ui->modSearchButton,ui->packSearchButton})
        connect(button,&QPushButton::clicked,timer,&QTimer::stop);
    connect(ui->stack,&QStackedWidget::currentChanged,timer,&QTimer::stop);
    connect(timer,&QTimer::timeout,this,[this,timer]{
        if (extraBusy || sh.mods.st.busy || sh.packs.st.busy) {timer->start();return;}
        if (ui->stack->currentIndex()==1 && onlineMods) runModSearch(false);
        if (ui->stack->currentIndex()==2 && onlinePacks) runPackSearch(false);
    });
    selectCatalog(false,true);
    selectCatalog(true,true);
}

void MainWindow::selectCatalog(bool packs,bool online) {
    auto* d=desktop;
    if (packs) {
        onlinePacks=online;
        (online?d->packOnline:d->packLocal)->setChecked(true);
        d->packBrowser.pane->setVisible(online);
        ui->packsHint->setVisible(!online);
        ui->cardPackInstalled->setVisible(!online);
        ui->packsHint->setText(online ? local("Вибери завантажувач для пошуку на Modrinth.","Choose a loader to search Modrinth."):
            local("Двічі клацни збірку, щоб перейти до неї.","Double-click an instance to open it."));
    } else {
        onlineMods=online;
        (online?d->modOnline:d->modLocal)->setChecked(true);
        d->modBrowser.pane->setVisible(online);
        ui->modsHint->setVisible(!online);
        ui->cardModInstalled->setVisible(!online);
        if (!online) refreshInstalledList();
        else if (ui->stack->currentIndex()==1) refreshModIndex();
    }
}

void MainWindow::translateLibrary() {
    auto* d=desktop;
    for (auto* b:{ui->modMoreButton,ui->packMoreButton,ui->modSearchButton,ui->packSearchButton})
        b->setText({});
    for (auto* b:{ui->modSearchButton,ui->packSearchButton})
        b->setToolTip(local("Оновити пошук","Refresh search"));
    ui->packSearchEdit->setPlaceholderText(local("Пошук модпаків…","Search modpacks…"));
    d->batch->setText(local("Вибрати кілька","Select multiple"));
    d->modBrowser.translate(false);
    d->packBrowser.translate(true);
    d->modBrowser.setType(qs(contentType()));
    d->packBrowser.setType("modpack");
    for (auto* b:{d->modOnline,d->packOnline}) b->setText(local("Каталог","Discover"));
    for (auto* b:{d->modLocal,d->packLocal}) b->setText(local("Встановлено","Installed"));
    ui->modSearchEdit->setPlaceholderText(local("Назва або посилання Modrinth","Name or Modrinth URL"));
    ui->packResultsCaption->setText(local("ЗБІРКИ НА MODRINTH","MODRINTH MODPACKS"));
    ui->modRemoveButton->setText(local("В архів","Archive"));
    d->modFilter->setPlaceholderText(local("Фільтр за назвою файлу","Filter by file name"));
    d->enabledFilter->setItemText(0,local("Усі моди","All mods"));
    d->enabledFilter->setItemText(1,local("Увімкнені","Enabled"));
    d->enabledFilter->setItemText(2,local("Вимкнені","Disabled"));
    d->usePack->setText(local("Вибрати","Select"));
    d->importFiles->setText(local("Імпорт","Import"));
    d->modFolder->setText(local("Папка","Folder"));
    d->packHint->setText(local("Поки що немає збірок. Створи власну або знайди готову на Modrinth.",
                                "Create your first instance or find a modpack on Modrinth."));
    selectCatalog(true,onlinePacks);
    filterLocal();
}

void MainWindow::filterLocal() {
    auto* d=desktop;
    int visible=0;
    const int state=contentType()=="mod"?d->enabledFilter->currentIndex():0;
    auto* list=ui->installedList;
    for (int i=0;i<list->count();++i) {
        auto* row=list->item(i);
        const bool off=row->text().endsWith(".jar.disabled");
        bool show=row->text().contains(d->modFilter->text(),Qt::CaseInsensitive)
                  && (!state || (state==2)==off);
        row->setHidden(!show);
        row->setToolTip(row->text());
        if (row->icon().isNull()) row->setIcon(projectAvatar(row->text()));
        row->setSizeHint({0,58});
        row->setForeground(QColor(off?"#94a2b2":"#f2f5f8"));
        if (show) ++visible;
    }
    list->setIconSize({42,42});
    list->setVisible(visible>0);
    d->localHint->setVisible(!visible);
    d->localHint->setText(list->count()?local("Збігів немає. Зміни фільтр.","No matches. Adjust the filter."):
        local("Тут ще немає файлів. Відкрий Modrinth або натисни «Імпорт».",
              "No files yet. Open Modrinth or choose Import."));
}

void MainWindow::refreshLibrary() {
    auto* d=desktop;
    refreshDiscover();
    const bool mods=contentType()=="mod";
    const bool vanilla=mods && currentLoader()==core::Loader::Vanilla;
    d->enabledFilter->setVisible(mods);
    d->switchLoader->setVisible(vanilla);
    d->switchLoader->setEnabled(!locked());
    d->switchLoader->setText(currentVersionId().startsWith("pack:")?local("Нова збірка","New instance"):
                             local("Вибрати Fabric","Use Fabric"));
    d->importFiles->setEnabled(!locked() && !vanilla && !currentVersionId().isEmpty());
    d->usePack->setEnabled(!locked() && ui->installedPacks->currentItem());
    const bool empty=ui->installedPacks->count()==0;
    d->packHint->setVisible(empty);
    ui->installedPacks->setVisible(!empty);
    ui->packModsList->setVisible(!empty);
    ui->packModsCaption->setVisible(!empty);
    ui->packPreviewNote->setVisible(!empty && previewInstalled);
    ui->packPreviewTitle->setVisible(!empty && previewInstalled);
    ui->packPreviewImage->setVisible(!empty && previewInstalled);
    ui->packRemoveButton->setVisible(!empty);
    d->usePack->setVisible(!empty);
    packFilter->setEnabled(!sh.packs.st.busy);
    ui->packSortBox->setEnabled(!sh.packs.st.busy);
    ui->modSortBox->setEnabled(!sh.mods.st.busy);
    ui->modCategoryBox->setEnabled(!sh.mods.st.busy);
    const auto* item=ui->installedList->currentItem();
    ui->modToggleButton->setText(item && item->text().endsWith(".disabled")?
                                local("Увімкнути","Enable"):local("Вимкнути","Disable"));
    if (d->localStatus->isVisible()) elideLabel(d->localStatus,ui->modStatusLabel->text());
    if (!onlinePacks) {
        if (sh.packs.st.busy) ui->packsHint->setText(ui->packStatusLabel->text());
        else ui->packsHint->setText(local("Двічі клацни збірку, щоб перейти до неї.","Double-click an instance to open it."));
    }
}

void MainWindow::fileImport(QStringList files) {
    Target t;
    if (locked() || !currentTarget(t)) return;
    const auto kind=contentType();
    if (kind=="mod" && t.loader==core::Loader::Vanilla) return;
    if (files.isEmpty()) files=QFileDialog::getOpenFileNames(this,desktop->importFiles->text(),{},
        kind=="mod"?"Java (*.jar)":"ZIP (*.zip)");
    if (files.empty() || locked()) return;
    if (kind=="mod" && QMessageBox::question(this,"Java",
        local("Моди містять виконуваний код. Імпортувати вибрані файли з довіреного джерела?",
              "Mods contain executable code. Import the selected files from a trusted source?"),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    Target current;
    if (locked() || !currentTarget(current) || current.dir!=t.dir || current.mc!=t.mc || kind!=contentType()) return;
    extraBusy=true;
    background(this,[files,kind,t]{
        const auto target=t.dir/core::contentFolder(kind);
        if (core::fs::is_symlink(t.dir) || core::fs::is_symlink(target)) throw std::runtime_error("Invalid add-on folder");
        core::fs::create_directories(target);
        int count=0;
        for (const auto& path:files) {
            QFileInfo f(path);
            if (!f.isFile() || f.isSymLink() || f.suffix()!=(kind=="mod"?"jar":"zip")) continue;
            auto dest=target/core::fs::u8path(f.fileName().toStdString());
            if (kind=="mod" && core::fs::exists(core::fs::path(dest).concat(".disabled"))) continue;
            if (QFile::copy(path,qs(core::u8(dest)))) {
                ++count;
                if (kind=="mod") core::logMod(dest,"import");
            }
        }
        return count;
    },[this,n=files.size()](int count) {
        extraBusy=false;
        sh.installedDirty=true;
        postNotice(local("Імпортовано файлів · %1","Files imported · %1").arg(count));
        sh.mods.st.setText(local("Імпортовано %1 з %2. Файли не перезаписано.","Imported %1 of %2. No files overwritten.").arg(count).arg(n).toStdString());
    },[this](QString msg){extraBusy=false;error(this,msg);});
}
