#include "view.h"
#include <QTextBrowser>
#include <QUrlQuery>
#include <QScrollBar>
#include <QRegularExpression>

using namespace extras;
using namespace desktopui;
namespace {
// Never let Markdown open a local file or initiate a network request.
class Article final : public QTextBrowser {
public:
    Article() {
        setOpenLinks(false); setOpenExternalLinks(false);
        connect(this,&QTextBrowser::anchorClicked,this,[](const QUrl& u){
            if (u.scheme()=="https" && u.userInfo().isEmpty() && !u.host().isEmpty()) QDesktopServices::openUrl(u);
        });
    }
    QVariant loadResource(int,const QUrl&) override {return {};}
};
struct Detail {
    QString body;
    QStringList pictures;
    core::json versions=core::json::array();
    std::map<std::string,QString> names;
};
Detail projectData(const std::string& id,const std::string& mc,const std::string& loader) {
    const auto url="https://api.modrinth.com/v2/project/"+core::urlEncode(id);
    auto project=core::json::parse(core::httpGet(url));
    Detail data;
    data.body=qs(project.value("body","")).left(75000);
    for (const auto& g:project["gallery"]) {
        auto path=qs(g.value("url",""));
        if (path.startsWith("https://cdn.modrinth.com/")) data.pictures.append(path);
    }
    std::string query="?include_changelog=false";
    if (!mc.empty()) query+="&game_versions="+core::urlEncode(core::json::array({mc}).dump());
    if (!loader.empty()) query+="&loaders="+core::urlEncode(core::json::array({loader}).dump());
    auto versions=core::json::parse(core::httpGet(url+"/version"+query));
    core::json ids=core::json::array();
    for (const auto& v:versions) {
        if (!v.is_object() || v.value("project_id","")!=id || !v.contains("files") || v.at("files").empty()) continue;
        data.versions.push_back(v);
        if (!v.contains("dependencies")) continue;
        for (const auto& dep:v.at("dependencies")) {
            if (!dep.contains("project_id") || !dep.at("project_id").is_string()) continue;
            const auto key=dep.at("project_id").get<std::string>();
            if (ids.size()<75 && data.names.emplace(key,qs(key)).second) ids.push_back(key);
        }
    }
    if (!ids.empty()) try {
        auto projects=core::json::parse(core::httpGet("https://api.modrinth.com/v2/projects?ids="+core::urlEncode(ids.dump())));
        for (const auto& p:projects) data.names[p.at("id").get<std::string>()]=qs(p.value("title",""));
    } catch (...) { /* Show project identifiers when titles are unavailable. */ }
    return data;
}
QIcon iconFor(const core::ModHit& hit) {
    auto path=core::cachedIcon(hit.projectId);
    if (!path.empty()) {
        auto img=readProjectIcon(qs(core::u8(path)));
        if (!img.isNull()) return QIcon(QPixmap::fromImage(img));
    }
    return projectAvatar(qs(hit.title));
}
}

void MainWindow::setFavorite(const core::ModHit& h,const std::string& kind,bool value) {
    if (value) favorites[h.projectId]={{"title",h.title},{"author",h.author},{"kind",kind},{"description",h.description}};
    else favorites.erase(h.projectId);
    for (auto* b:findChildren<QPushButton*>("likeProject"))
        if (b->property("project").toString()==qs(h.projectId)) b->setChecked(value);
    postNotice((value?local("Додано у вибране · ","Saved · "):local("Вилучено з вибраного · ","Removed · "))+qs(h.title));
    refreshFavorites();
}

void MainWindow::refreshFavorites() {
    auto* d=desktop;
    d->likes->clear();
    d->savedHint->setText(favorites.empty()?local("Натисни сердечко на картці проєкту.","Click a heart on a project card."):
        local("Двічі натисни проєкт, щоб побачити версії та залежності.","Double-click a project for its versions and dependencies."));
    for (auto it=favorites.begin();it!=favorites.end();++it) {
        if (!it.value().is_object()) continue;
        core::ModHit h;
        h.projectId=it.key();h.title=it.value().value("title",it.key());
        auto kind=it.value().value("kind","mod");
        auto label=kind=="modpack"?local("Модпак","Modpack"):kind=="mod"?local("Мод","Mod"):tagName(qs(kind));
        auto* row=new QListWidgetItem(iconFor(h),qs(h.title)+"\n"+label+"    ·    "+qs(it.value().value("author","")),d->likes);
        row->setData(Qt::UserRole,qs(it.key()));
        row->setSizeHint({0,64});
    }
}

void MainWindow::openProject(const core::ModHit& hit,const std::string& kind) {
    Target target;
    if (!currentTarget(target)) return;
    const bool pack=kind=="modpack",mod=kind=="mod";
    auto mc=pack?desktop->packBrowser.version->currentData().toString().toStdString():target.mc;
    std::string loader=pack?core::loaderSlug(modpackLoader()):mod?
        core::loaderSlug(target.loader==core::Loader::Vanilla?core::Loader::Fabric:target.loader):"";
    const QString id=qs(hit.projectId);
    auto* dialog=new QDialog(this);
    dialog->setObjectName("projectDetail");
    dialog->setWindowTitle("Modrinth · "+qs(hit.title));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(850,590);
    auto* layout=new QVBoxLayout(dialog);
    layout->setContentsMargins(24,22,24,21);
    layout->setSpacing(14);
    auto* top=new QHBoxLayout;
    top->setSpacing(16);
    auto* icon=caption("cover");
    icon->setPixmap(iconFor(hit).pixmap(78,78));
    top->addWidget(icon);
    auto* title=new QVBoxLayout;
    auto* heading=caption("sectionHeading",qs(hit.title));
    fitText(heading);
    heading->setToolTip(qs(hit.title));
    title->addWidget(heading);
    title->addWidget(caption("detail",qs(hit.author)+"    ·    Minecraft "+(mc.empty()?local("усі версії","all"):qs(mc))+"    "+tagName(qs(loader))));
    top->addLayout(title,1);
    auto* like=actionButton("likeProject",Heart);
    like->setCheckable(true);
    like->setProperty("project",id);
    like->setChecked(favorites.contains(hit.projectId));
    like->setText(local("Вибране","Favorite"));
    connect(like,&QPushButton::clicked,dialog,[this,hit,kind](bool v){setFavorite(hit,kind,v);});
    top->addWidget(like);
    auto* external=actionButton("projectSite",Arrow);
    external->setText("Modrinth");
    connect(external,&QPushButton::clicked,dialog,[id,kind]{QDesktopServices::openUrl(QUrl("https://modrinth.com/"+qs(kind)+"/"+QUrl::toPercentEncoding(id)));});
    top->addWidget(external);
    layout->addLayout(top);
    auto* tabs=new QTabWidget;
    auto* article=new Article;
    article->setPlainText(qs(hit.description));
    tabs->addTab(article,local("Опис","Overview"));
    auto* gallery=new QWidget;
    auto* galleryLayout=new QHBoxLayout(gallery);
    auto* back=actionButton("previousImage",Back);
    auto* next=actionButton("nextImage",Arrow);
    auto* photo=caption("detail",local("Немає скриншотів","No screenshots"));
    photo->setAlignment(Qt::AlignCenter);
    photo->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    galleryLayout->addWidget(back);
    auto* middle=new QVBoxLayout;
    galleryLayout->addLayout(middle,1);
    middle->addWidget(photo,1);
    auto* expand=actionButton("expandPhoto",Camera);
    expand->setText(local("На весь екран","Full screen"));
    expand->setEnabled(false);
    middle->addWidget(expand,0,Qt::AlignHCenter);
    connect(expand,&QPushButton::clicked,dialog,[dialog,photo]{
        fullScreenPhoto(dialog,photo->property("source").value<QImage>());
    });
    galleryLayout->addWidget(next);
    tabs->addTab(gallery,local("Скриншоти","Screenshots"));
    auto* builds=new QListWidget;
    builds->setObjectName("projectVersions");
    tabs->addTab(builds,local("Версії","Versions"));
    auto* deps=new QListWidget;
    tabs->addTab(deps,local("Залежності","Dependencies"));
    if (mod || pack) {
        auto* related=new QListWidget;
        related->setWordWrap(true);
        auto index=tabs->addTab(related,local("Схожі","Similar"));
        auto results=std::make_shared<std::vector<core::ModHit>>();
        connect(tabs,&QTabWidget::currentChanged,dialog,[=](int current){
            if (current!=index || related->count()) return;
            related->addItem(local("Шукаю…","Searching…"));
            background(dialog,[=]{
                core::SearchParams params;
                params.projectType=kind;params.loader=loader;
                if (!mc.empty()) params.versions={mc};
                auto project=core::json::parse(core::httpGet("https://api.modrinth.com/v2/project/"+core::urlEncode(hit.projectId)));
                for (auto& category:project.at("categories")) {
                    auto tag=category.get<std::string>();
                    if (tag!="fabric" && tag!="forge" && tag!="neoforge" && tag!="quilt") {params.category=tag;break;}
                }
                return core::searchProjects(params);
            },[=](const std::vector<core::ModHit>& matches){
                related->clear();
                for (const auto& h:matches) if (h.projectId!=hit.projectId && results->size()<8) {
                    results->push_back(h);
                    auto* row=new QListWidgetItem(iconFor(h),qs(h.title)+"  ·  "+qs(h.author)+"\n"+qs(h.description).left(130),related);
                    row->setToolTip(local("Відкрити проєкт","Open project"));
                }
                if (results->empty()) related->addItem(local("Немає збігів","No matches"));
            },[related](QString why){related->clear();related->addItem(why);});
        });
        connect(related,&QListWidget::itemActivated,dialog,[=](QListWidgetItem* row){
            auto i=size_t(related->row(row));
            if (i>=results->size()) return;
            auto selected=results->at(i);
            dialog->reject();openProject(selected,kind);
        });
    }
    layout->addWidget(tabs,1);
    auto* status=caption("detail",local("Отримую сумісні версії…","Loading compatible versions…"));
    status->setWordWrap(true);
    layout->addWidget(status);
    auto* bottom=new QHBoxLayout;
    auto* version=new QComboBox;
    version->setObjectName("versionChoice");
    version->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    version->setMinimumContentsLength(8);
    auto* install=actionButton("primaryAction",Save);
    install->setText(local("Встановити","Install"));
    auto* close=new QPushButton(local("Закрити","Close"));
    bottom->addWidget(version,1);
    auto* translate=actionButton("translate",Arrow);
    translate->setText(local("Перекласти ↗","Ukrainian ↗"));
    translate->setToolTip(local("Відкрити публічний опис у Google Перекладачі","Open public description in Google Translate"));
    connect(translate,&QPushButton::clicked,dialog,[article,dialog]{
        auto text=article->toPlainText().trimmed().left(1500);
        if (text.isEmpty()) return;
        if (QMessageBox::question(dialog,"Google Translate",
            local("Відкрити до 1500 символів опису в Google Перекладачі?",
                  "Open up to 1,500 characters of the description in Google Translate?"))!=QMessageBox::Yes) return;
        QUrl url("https://translate.google.com/");
        QUrlQuery query;
        query.addQueryItem("sl","auto");query.addQueryItem("tl","uk");
        query.addQueryItem("text",QString::fromLatin1(QUrl::toPercentEncoding(text)));
        query.addQueryItem("op","translate");url.setQuery(query);
        if (!QDesktopServices::openUrl(url)) error(dialog,url.host());
    });
    bottom->addWidget(translate);
    bottom->addWidget(close);
    bottom->addWidget(install);
    layout->addLayout(bottom);
    connect(close,&QPushButton::clicked,dialog,&QDialog::reject);
    auto data=std::make_shared<Detail>();
    auto slide=[=](int delta){
        const int n=int(data->pictures.size());
        if (!n) return;
        const int index=(photo->property("index").toInt()+delta+n)%n;
        expand->setEnabled(false);
        photo->setProperty("index",index);
        auto path=data->pictures.at(index);
        photo->setText(local("Завантаження…","Loading…"));
        background(dialog,[path]{
            auto u=path.toStdString();
            auto dest=core::rootDir()/"cache"/"gallery"/(std::to_string(std::hash<std::string>{}(u))+".image");
            if (!core::downloadFile(u,dest)) return QImage();
            return readProjectIcon(qs(core::u8(dest)),1400);
        },[photo,index,expand](QImage img){
            if (index!=photo->property("index").toInt()) return;
            photo->setProperty("source",img);expand->setEnabled(!img.isNull());
            if (img.isNull()) photo->setText(local("Зображення недоступне","Image unavailable"));
            else photo->setPixmap(QPixmap::fromImage(img).scaled(photo->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
        },[photo](QString){photo->setText(local("Зображення недоступне","Image unavailable"));});
    };
    for (auto* b:{back,next,install}) b->setEnabled(false);
    connect(back,&QPushButton::clicked,dialog,[slide]{slide(-1);});
    connect(next,&QPushButton::clicked,dialog,[slide]{slide(1);});
    connect(tabs,&QTabWidget::currentChanged,dialog,[=](int tab){
        if (tab==1 && !photo->property("index").isValid()) slide(0);
    });
    connect(builds,&QListWidget::currentRowChanged,version,&QComboBox::setCurrentIndex);
    connect(version,&QComboBox::currentIndexChanged,dialog,[=](int index){
        if (index<0 || size_t(index)>=data->versions.size()) return;
        builds->setCurrentRow(index);
        const auto& v=data->versions.at(index);
        deps->clear();
        if (v.contains("dependencies")) for (const auto& dep:v.at("dependencies")) {
            QString name;
            if (dep.contains("project_id") && dep.at("project_id").is_string()) {
                const auto key=dep.at("project_id").get<std::string>();
                name=data->names.count(key)?data->names.at(key):qs(key);
            } else if (dep.contains("file_name") && dep.at("file_name").is_string()) name=qs(dep.at("file_name").get<std::string>());
            if (dep.contains("version_id") && dep.at("version_id").is_string()) name+="   ·   "+qs(dep.at("version_id").get<std::string>());
            auto type=dep.value("dependency_type","");
            const auto label=type=="required"?local("Обов’язково","Required"):type=="optional"?local("За бажанням","Optional"):
                type=="incompatible"?local("Несумісно","Incompatible"):local("Вбудовано","Embedded");
            deps->addItem(label+"    ·    "+name);
        }
        if (!deps->count()) deps->addItem(local("Автор не вказав залежностей.","No dependencies listed."));
        auto note=(mod||pack)?local("Вибрана версія · ","Selected version · ")+qs(v.value("version_number","")):
                              local("Буде встановлено останню сумісну версію.","Installs the latest compatible version.");
        status->setText(note.left(150));
    });
    if (mod) {
        auto* timer=new QTimer(dialog);
        auto sync=[=]{updateModAction(install,hit.projectId,qs(hit.title),version->count()>0);};
        connect(timer,&QTimer::timeout,dialog,sync);
        timer->start(250);
        sync();
    }
    connect(install,&QPushButton::clicked,dialog,[=]{
        if (extraBusy || sh.st.busy || sh.st.gameRunning) return;
        Target now;
        if (!currentTarget(now) || now.dir!=target.dir || now.loader!=target.loader || now.mc!=target.mc) {
            error(dialog,local("Збірка змінилася. Відкрий проєкт знову.","Instance changed. Reopen the project."));return;
        }
        if (mod && install->property("removeMod").toBool()) {
            dialog->accept();
            removeCatalogMod(hit.projectId);
            return;
        }
        if (version->currentIndex()<0) return;
        auto pin=version->currentData().toString().toStdString();
        dialog->accept();
        queueProject(hit,kind,pin);
    });
    dialog->open();
    background(dialog,[=]{return projectData(hit.projectId,mc,loader);},[=](Detail result) {
        *data=std::move(result);
        QString body=data->body;
        body.remove(QRegularExpression("<[^>]*>"));
        body.remove(QRegularExpression("!\\[[^\\]]*\\]\\([^\\)]*\\)"));
        article->document()->setMarkdown(qs(hit.description)+"\n\n"+body.trimmed(),QTextDocument::MarkdownFeatures{QTextDocument::MarkdownNoHTML,QTextDocument::MarkdownDialectGitHub});
        article->verticalScrollBar()->setValue(0);
        tabs->setTabText(1,local("Скриншоти · %1","Screenshots · %1").arg(data->pictures.size()));
        next->setEnabled(data->pictures.size()>1);back->setEnabled(data->pictures.size()>1);
        if (tabs->currentIndex()==1) slide(0);
        status->setText(local("Немає сумісних версій для цієї збірки.","No compatible versions for this instance."));
        for (const auto& v:data->versions) {
            auto label=qs(v.value("version_number",""))+"   ·   "+qs(v.value("version_type",""))+"   ·   "+qs(v.value("date_published","")).left(10);
            builds->addItem(label);
            version->addItem(label,qs(v.at("id").get<std::string>()));
        }
        version->setEnabled(mod || pack);
        if (mod) updateModAction(install,hit.projectId,qs(hit.title),version->count()>0);
        else install->setEnabled(version->count()>0);
    },[status](QString why){status->setText(why.left(170));});
}
