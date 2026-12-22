#include "view.h"
#include <QSignalBlocker>
#include <QStyle>
#include <QTextDocument>
#include <QScrollBar>
#include <QUrl>

using namespace extras;
using namespace desktopui;

namespace {
class CardDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter*,const QStyleOptionViewItem&,const QModelIndex&) const override {}
    void updateEditorGeometry(QWidget* widget,const QStyleOptionViewItem& opt,const QModelIndex&) const override {
        widget->setGeometry(opt.rect);
    }
};
struct Tag {
    const char *id,*uk,*en;
};
const Tag labels[]={
    {"adventure","Пригоди","Adventure"},{"optimization","Оптимізація","Optimization"},
    {"utility","Утиліти","Utility"},{"decoration","Декор","Decoration"},
    {"technology","Технології","Technology"},{"magic","Магія","Magic"},
    {"worldgen","Генерація світу","World generation"},{"library","Бібліотеки","Library"},
    {"equipment","Спорядження","Equipment"},{"mobs","Моби","Mobs"},
    {"food","Їжа","Food"},{"game-mechanics","Механіки","Game mechanics"},
    {"storage","Зберігання","Storage"},{"transportation","Транспорт","Transportation"},
    {"lightweight","Легкі","Lightweight"},{"multiplayer","Мережева гра","Multiplayer"},
    {"challenging","Складні","Challenging"},{"combat","Бої","Combat"},
    {"quests","Завдання","Quests"},{"kitchen-sink","Змішані","Kitchen sink"},
    {"atmosphere","Атмосфера","Atmosphere"},{"realistic","Реалізм","Realistic"},
    {"fantasy","Фентезі","Fantasy"},{"cartoon","Мультяшні","Cartoon"},
    {"vanilla-like","Стиль Vanilla","Vanilla-like"},{"pixelated","Піксельні","Pixelated"},
    {"gui","Інтерфейс","Interface"},{"models","Моделі","Models"},
    {"fonts","Шрифти","Fonts"},{"audio","Звуки","Audio"},
    {"fabric","Fabric","Fabric"},{"forge","Forge","Forge"},{"neoforge","NeoForge","NeoForge"},
    {"quilt","Quilt","Quilt"},{"iris","Iris","Iris"},{"optifine","OptiFine","OptiFine"}
};
QStringList categoryIds(const QString& name) {
    if (name=="modpack") return {"adventure","optimization","lightweight","multiplayer","challenging",
                                "combat","magic","quests","technology","kitchen-sink"};
    if (name=="shader") return {"realistic","fantasy","cartoon","vanilla-like","atmosphere"};
    if (name=="resourcepack") return {"realistic","vanilla-like","gui","models","fonts","audio"};
    return {"adventure","optimization","utility","decoration","technology","magic","worldgen",
            "library","equipment","mobs","food","game-mechanics","storage","transportation"};
}
void restrictWidth(QComboBox* combo,int w) {
    combo->setMinimumContentsLength(1);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setFixedWidth(w);
}
}

QString desktopui::tagName(QString key) {
    for (const auto& t:labels) if (key==t.id) return local(t.uk,t.en);
    if (!key.isEmpty()) key[0]=key.at(0).toUpper();
    return key.replace('-',' ');
}

void Discover::setType(const QString& name) {
    bool changed=name!=type;
    type=name;
    const auto ids=categoryIds(name);
    for (int i=0;i<categories.size();++i) {
        auto* box=categories.at(i);
        QSignalBlocker block(box);
        if (changed) box->setChecked(false);
        box->setVisible(i<ids.size());
        box->setProperty("category",ids.value(i));
        box->setText(tagName(ids.value(i)));
    }
    const bool hasLoader=name=="modpack" || name=="mod";
    loaderTitle->setVisible(hasLoader);
    loader->setVisible(hasLoader);
    environmentTitle->setVisible(hasLoader);
    environment->setVisible(hasLoader);
    if (changed) {
        QSignalBlocker block(environment);
        environment->setCurrentIndex(0);
        offset=total=0;
    }
}

void Discover::translate(bool packs) {
    tabs.at(0)->setText(local("Моди","Mods"));
    tabs.at(1)->setText(local("Модпаки","Modpacks"));
    tabs.at(2)->setText(local("Ресурспаки","Resource packs"));
    tabs.at(3)->setText(local("Шейдери","Shaders"));
    versionTitle->setText(local("Версія гри","Game version"));
    loaderTitle->setText(local("Завантажувач","Loader"));
    categoryTitle->setText(local("Категорії","Categories"));
    environmentTitle->setText(local("Середовище","Environment"));
    environment->setItemText(0,local("Усі","Any"));
    environment->setItemText(1,local("Клієнт","Client"));
    environment->setItemText(2,local("Сервер","Server"));
    sortTitle->setText(local("Сортування","Sort by"));
    reset->setText(local("Скинути фільтри","Reset filters"));
    previous->setToolTip(local("Попередня сторінка","Previous page"));
    next->setToolTip(local("Наступна сторінка","Next page"));
    limit->setToolTip(local("Проєктів на сторінці","Projects per page"));
    if (packs && version->count()) version->setItemText(0,local("Усі версії","All versions"));
}

void Discover::apply(core::SearchParams& p) const {
    p.limit=limit->currentText().toInt();
    p.offset=offset;
    p.category.clear();
    for (auto* box:categories) if (box->isChecked() && !box->isHidden())
        p.categories.push_back(box->property("category").toString().toStdString());
    if (!environment->isHidden()) p.environment=environment->currentData().toString().toStdString();
    if (p.projectType=="modpack" && !version->currentData().toString().isEmpty())
        p.versions={version->currentData().toString().toStdString()};
}

void MainWindow::openLibrary(int type,bool online) {
    const bool packs=type==1;
    if (!packs) {
        const int idx=type==0?0:type==2?2:1;
        if (typeBox->currentIndex()!=idx && sh.mods.st.busy) return;
        typeBox->setCurrentIndex(idx);
    }
    (packs?ui->navPacks:ui->navMods)->setChecked(true);
    selectCatalog(packs,online);
    ui->stack->setCurrentIndex(packs?2:1);
    refreshDiscover();
}

void MainWindow::setupDiscover(bool packs) {
    auto* d=desktop;
    auto* panel=packs?&d->packBrowser:&d->modBrowser;
    auto* layout=packs?ui->pagePacksLayout:ui->pageModsLayout;
    auto* results=packs?ui->packResults:ui->modResults;
    auto* page=layout->parentWidget();
    auto* search=packs?ui->packSearchEdit:ui->modSearchEdit;
    auto* searchButton=packs?ui->packSearchButton:ui->modSearchButton;
    auto* sorting=packs?ui->packSortBox:ui->modSortBox;
    auto* status=packs?ui->packStatusLabel:ui->modStatusLabel;
    auto* oldCard=packs?ui->cardPackResults:ui->cardModResults;
    auto* oldRow=packs?ui->packSearchRow:ui->modSearchRow;
    auto* title=packs?ui->packsTitle:ui->modsTitle;
    page->setAttribute(Qt::WA_StyledBackground);
    page->setProperty("discoveryPage",true);
    layout->setContentsMargins(20,14,20,14);
    layout->setSpacing(12);
    oldCard->hide();
    title->hide();
    if (!packs) {typeBox->hide();ui->modCategoryBox->hide();}
    layout->removeItem(oldRow);
    delete oldRow;

    auto* head=new QHBoxLayout;
    head->setSpacing(5);
    auto* tabs=new QButtonGroup(page);
    int i=0;
    for (Mark mark:{Puzzle,Layers,Brush,Sun}) {
        auto* tab=actionButton("catalogSection",mark);
        tab->setCheckable(true);
        tab->setProperty("section",i);
        tabs->addButton(tab);
        panel->tabs.append(tab);
        head->addWidget(tab);
        connect(tab,&QPushButton::clicked,this,[this,i,packs]{
            openLibrary(i,packs?onlinePacks:onlineMods);
        });
        ++i;
    }
    head->addStretch();
    auto* views=new QButtonGroup(page);
    auto* online=actionButton(packs?"discoverPacksTab":"discoverTab",Search);
    auto* installed=actionButton(packs?"installedPacksTab":"installedTab",Folder);
    if (packs) {d->packOnline=online;d->packLocal=installed;}
    else {d->modOnline=online;d->modLocal=installed;}
    for (auto* b:{online,installed}) {
        b->setCheckable(true);
        b->setProperty("viewSwitch",true);
        views->addButton(b);
        head->addWidget(b);
    }
    connect(online,&QPushButton::clicked,this,[this,packs]{selectCatalog(packs,true);});
    connect(installed,&QPushButton::clicked,this,[this,packs]{selectCatalog(packs,false);});
    layout->insertLayout(0,head);
    panel->pane=new QWidget;
    layout->insertWidget(1,panel->pane,1);
    auto* columns=new QHBoxLayout(panel->pane);
    columns->setContentsMargins(0,0,0,0);
    columns->setSpacing(16);

    // A scrollable filter column leaves the search and page controls in place.
    auto* side=new QFrame;
    side->setObjectName("filterColumn");
    side->setFixedWidth(202);
    auto* sideLayout=new QVBoxLayout(side);
    sideLayout->setContentsMargins(6,9,6,9);
    auto* scroller=new QScrollArea;
    scroller->setFrameShape(QFrame::NoFrame);
    scroller->setWidgetResizable(true);
    scroller->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    panel->filters=new QFrame;
    auto* fields=new QVBoxLayout(panel->filters);
    fields->setSpacing(7);
    fields->setContentsMargins(9,4,8,4);
    panel->version=new QComboBox;
    panel->version->setObjectName(packs?"packVersion":"modVersion");
    panel->loader=new QComboBox;
    panel->loader->setObjectName(packs?"packLoader":"modLoader");
    panel->loader->addItems({"Fabric","Forge","NeoForge"});
    if (packs) packFilter=panel->loader;
    panel->environment=new QComboBox;
    panel->environment->addItem("","");panel->environment->addItem("","client");panel->environment->addItem("","server");
    auto field=[&](QLabel*& label,QComboBox* box) {
        fields->addWidget(label=caption("filterTitle"));
        restrictWidth(box,166);
        fields->addWidget(box);
        fields->addSpacing(6);
    };
    field(panel->versionTitle,panel->version);
    field(panel->loaderTitle,panel->loader);
    field(panel->environmentTitle,panel->environment);
    fields->addWidget(panel->categoryTitle=caption("filterTitle"));
    auto invalidate=[this,panel,packs] {
        panel->offset=panel->total=0;
        panel->pending=true;
        if (packs) {sh.packs.ready=false;ui->packResults->clear();packsRequested=false;packHasMore=false;}
        else {sh.mods.ready=false;ui->modResults->clear();modsRequested=false;modHasMore=false;}
    };
    for (int index=0;index<categoryIds("mod").size();++index) {
        auto* check=new QCheckBox;
        check->setFixedHeight(23);
        fields->addWidget(check);
        panel->categories.append(check);
        connect(check,&QCheckBox::toggled,this,invalidate);
    }
    fields->addStretch();
    scroller->setWidget(panel->filters);
    panel->filters->setAutoFillBackground(false);
    sideLayout->addWidget(scroller,1);
    sideLayout->addWidget(panel->reset=actionButton("resetFilters",Refresh));
    columns->addWidget(side);
    auto* body=new QVBoxLayout;
    body->setSpacing(10);
    columns->addLayout(body,1);
    auto* row=new QHBoxLayout;
    row->setSpacing(8);
    search->addAction(QIcon(glyph(Search,17,QColor("#aab6c3"))),QLineEdit::LeadingPosition);
    search->setMinimumWidth(95);
    search->setFixedHeight(39);
    searchButton->setFixedSize(39,39);
    searchButton->setIcon(QIcon(glyph(Refresh,17)));
    searchButton->setIconSize({17,17});
    row->addWidget(search,1);
    row->addWidget(searchButton);
    row->addSpacing(4);
    row->addWidget(panel->sortTitle=caption("detail"));
    restrictWidth(sorting,146);
    row->addWidget(sorting);
    panel->limit=new QComboBox;
    panel->limit->addItems({"10","20","50"});
    panel->limit->setCurrentIndex(1);
    restrictWidth(panel->limit,86);
    row->addWidget(panel->limit);
    body->addLayout(row);
    connect(panel->limit,&QComboBox::currentIndexChanged,this,invalidate);
    connect(panel->environment,&QComboBox::currentIndexChanged,this,invalidate);
    connect(panel->loader,&QComboBox::currentIndexChanged,this,[this,packs,invalidate](int index){
        if (!packs && index>=0 && !currentVersionId().startsWith("pack:"))
            ui->loaderBox->setCurrentIndex(index+1);
        invalidate();
    });
    connect(panel->version,&QComboBox::currentIndexChanged,this,[this,panel,packs,invalidate]{
        if (!packs) {
            int idx=ui->versionBox->findData(panel->version->currentData());
            if (idx>=0) ui->versionBox->setCurrentIndex(idx);
        }
        invalidate();
    });
    connect(panel->reset,&QPushButton::clicked,this,[panel,packs,invalidate,search]{
        search->clear();
        for (auto* check:panel->categories) check->setChecked(false);
        panel->environment->setCurrentIndex(0);
        if (packs) {panel->version->setCurrentIndex(0);panel->loader->setCurrentIndex(0);}
        invalidate();
    });
    panel->empty=caption("catalogEmpty");
    panel->empty->setWordWrap(true);
    panel->empty->setAlignment(Qt::AlignCenter);
    body->addWidget(panel->empty,1);
    results->setItemDelegate(new CardDelegate(results));
    results->setProperty("projectList",true);
    results->setSelectionMode(QAbstractItemView::SingleSelection);
    results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    results->verticalScrollBar()->setSingleStep(38);
    results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    results->setFrameShape(QFrame::NoFrame);
    results->setSpacing(0);
    body->addWidget(results,1);
    if (packs) body->addWidget(ui->packProgress);
    auto* pager=new QHBoxLayout;
    pager->setSpacing(9);
    pager->addWidget(panel->summary=caption("resultCount"));
    fitText(status);
    pager->addWidget(status,1);
    if (!packs) {
        d->batch=actionButton("batchInstall",Layers);
        pager->addWidget(d->batch);
        connect(d->batch,&QPushButton::clicked,this,&MainWindow::installSelection);
    }
    panel->previous=actionButton("prevPage",Back);
    panel->next=packs?ui->packMoreButton:ui->modMoreButton;
    panel->next->setIcon(QIcon(glyph(Arrow,16)));
    for (auto* b:{panel->previous,panel->next}) b->setFixedSize(36,31);
    pager->addWidget(panel->previous);
    pager->addWidget(panel->pageLabel=caption("resultPage"));
    pager->addWidget(panel->next);
    connect(panel->previous,&QPushButton::clicked,this,[this,packs,panel]{
        panel->offset=qMax(0,panel->offset-panel->limit->currentText().toInt());
        if (packs) runPackSearch(false); else runModSearch(false);
    });
    connect(search,&QLineEdit::textChanged,this,[panel]{panel->offset=0;});
    body->addLayout(pager);
}

void MainWindow::fillDiscoverVersions() {
    auto* mods=desktop->modBrowser.version;
    auto* packs=desktop->packBrowser.version;
    QSignalBlocker modBlock(mods), packBlock(packs);
    const auto selected=packs->currentData();
    mods->clear();
    packs->clear();
    packs->addItem(local("Усі версії","All versions"),"");
    for (int i=0;i<ui->versionBox->count();++i) {
        auto id=ui->versionBox->itemData(i);
        mods->addItem(ui->versionBox->itemText(i),id);
    }
    mods->setCurrentIndex(ui->versionBox->currentIndex());
    {
        std::lock_guard<std::mutex> lk(sh.m);
        for (const auto& v:sh.versions) if (v.type=="release")
            packs->addItem(qs(v.id),qs(v.id));
    }
    packs->setCurrentIndex(qMax(0,packs->findData(selected)));
}

void MainWindow::refreshModIndex() {
    auto* d=desktop;
    const auto revision=++d->indexRevision;
    Target t;
    const auto dir=currentTarget(t)?t.dir/"mods":core::fs::path{};
    if (dir!=d->indexedDir) {
        d->indexedDir=dir;
        d->modIndex={};
    }
    d->indexing=!dir.empty();
    if (!d->indexing) return;
    const bool online=ui->stack->currentIndex()==1 && onlineMods && contentType()=="mod" && core::testRoot.empty();
    background(this,[dir,online,previous=d->modIndex]{return core::indexMods(dir,previous,online);},
        [d,revision](const core::ModIndex& index){
            if (revision!=d->indexRevision) return;
            d->modIndex=index;
            d->indexing=false;
        },[this,d,revision](QString message){
            if (revision!=d->indexRevision) return;
            d->indexing=false;
            sh.mods.st.setText(message.toStdString());
        });
}

void MainWindow::updateModAction(QPushButton* button,const std::string& id,const QString& title,bool canInstall) {
    const bool installed=desktop->modIndex.projects.count(id)!=0;
    const auto label=installed?local("Видалити","Remove"):local("Встановити","Install");
    if (button->text()!=label || !button->property("removeMod").isValid()) {
        if (!button->property("removeMod").isValid()) button->setProperty("installIcon",button->icon());
        button->setProperty("removeMod",installed);
        button->setText(label);
        button->setAccessibleName(label+" "+title);
        button->setIcon(installed?QIcon():button->property("installIcon").value<QIcon>());
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
    button->setEnabled(!desktop->indexing && !sh.st.busy && !sh.st.gameRunning && !extraBusy &&
                       sh.state==1 && (installed?!locked():canInstall));
}

void MainWindow::removeCatalogMod(const std::string& id) {
    Target t;
    auto* d=desktop;
    if (locked() || d->indexing || !currentTarget(t) || t.dir/"mods"!=d->indexedDir) return;
    const auto it=d->modIndex.projects.find(id);
    if (it==d->modIndex.projects.end()) return;
    const auto path=it->second;
    std::error_code ec;
    if (path.parent_path()==d->indexedDir && !core::fs::is_symlink(t.dir,ec) && !ec &&
        !core::fs::is_symlink(d->indexedDir,ec) && !ec &&
        core::fs::is_regular_file(core::fs::symlink_status(path,ec)) &&
        core::cachedModId(core::sha1File(path))==id)
        archiveAddon(path,true);
    refreshInstalledList();
    previousContext.clear();
}

void MainWindow::refreshDiscover() {
    const bool busy=locked();
    auto& mods=desktop->modBrowser;
    const auto kind=contentType();
    const bool profile=currentVersionId().startsWith("pack:");
    desktop->batch->setVisible(kind=="mod");
    desktop->batch->setEnabled(!busy && !desktop->indexing && ui->modResults->count()>0);
    {
        QSignalBlocker block(mods.version), block2(mods.loader);
        mods.version->setCurrentIndex(ui->versionBox->currentIndex());
        mods.version->setToolTip(mods.version->currentText());
        mods.loader->setCurrentIndex(qMax(0,int(currentLoader())-1));
        mods.loader->setEnabled(!profile);
        mods.loader->setToolTip(profile?local("Завантажувач задано у збірці","Loader set by the instance"):
            local("Змінює завантажувач на головній","Changes the loader on Home"));
    }
    for (bool packs:{false,true}) {
        auto& p=packs?desktop->packBrowser:mods;
        const auto& catalog=packs?sh.packs:sh.mods;
        auto* list=packs?ui->packResults:ui->modResults;
        auto* status=packs?ui->packStatusLabel:ui->modStatusLabel;
        const int section=packs ? 1 : kind=="mod" ? 0 : kind=="shader" ? 3 : 2;
        p.tabs.at(section)->setChecked(true);
        for (int i=0;i<p.tabs.size();++i)
            p.tabs.at(i)->setEnabled(i==1 || i==section || !sh.mods.st.busy);
        const bool enabled=!busy && sh.state==1;
        p.filters->setEnabled(enabled);
        p.reset->setEnabled(enabled);
        p.limit->setEnabled(enabled);
        p.previous->setEnabled(enabled && p.offset>0);
        p.next->setEnabled(enabled && (packs?packHasMore:modHasMore));
        const int count=list->count(),limit=p.limit->currentText().toInt();
        p.summary->setText(count?local("%1–%2 з %3","%1–%2 of %3").arg(p.offset+1).arg(p.offset+count).arg(p.total):QString());
        p.pageLabel->setText(QString("%1 / %2").arg(1+p.offset/limit).arg(qMax(1,(p.total+limit-1)/limit)));
        if (status->text()==i18n::tr(i18n::Found).arg(count)) status->clear();
        status->setToolTip(status->text());
        if (!count) {
            QString text;
            if (sh.state==0 || catalog.querying || p.pending)
                text=local("Завантажую проєкти…","Loading projects…");
            else if (sh.state!=1 || (!packs && currentVersionId().isEmpty()))
                text=local("Онови список версій у налаштуваннях.","Refresh game versions in settings.");
            else if (status->text().isEmpty() || status->text()==i18n::tr(i18n::NothingFound))
                text=local("Нічого не знайдено. Зміни запит або скинь фільтри.",
                           "No results. Try another search or reset filters.");
            else text=status->text().left(220);
            p.empty->setText(text);
        }
        p.empty->setVisible(count==0);
        list->setVisible(count>0);
        for (int i=0;i<count;++i) {
            auto* card=static_cast<ProjectCard*>(list->itemWidget(list->item(i)));
            if (!card) continue;
            if (!packs && kind=="mod")
                updateModAction(card->install,list->item(i)->data(Qt::UserRole).toString().toStdString(),
                                card->property("projectTitle").toString(),true);
            else card->install->setEnabled(!sh.st.busy && !sh.st.gameRunning && !extraBusy && sh.state==1);
        }
    }
}

void MainWindow::mountProject(QListWidget* list,QListWidgetItem* item,const core::ModHit& hit) {
    const bool packs=list==ui->packResults;
    const auto type=packs?std::string("modpack"):contentType();
    auto* card=new ProjectCard(hit,list->viewport());
    card->setArtwork(item->icon());
    list->setItemWidget(item,card);
    card->favorite->setProperty("project",qs(hit.projectId));
    card->favorite->setChecked(favorites.contains(hit.projectId));
    connect(card->favorite,&QPushButton::clicked,this,[this,hit,type](bool checked){
        setFavorite(hit,type,checked);
    });
    connect(card,&QPushButton::clicked,this,[this,hit,type]{openProject(hit,type);});
    if (type=="mod") {
        card->setProperty("projectTitle",qs(hit.title));
        updateModAction(card->install,hit.projectId,qs(hit.title),true);
    }
    connect(card->install,&QPushButton::clicked,this,[this,hit,type,card]{
        if (type=="mod" && card->install->property("removeMod").toBool()) removeCatalogMod(hit.projectId);
        else queueProject(hit,type);
    });
}
