#include "mainwindow.h"
#include "i18n.h"
#include "modstate.hpp"
#ifdef CYBER_INTEL_UI
#include "intel/view.h"
#endif
#include "ui_mainwindow.h"

#include <QCloseEvent>
#include <QColor>
#include <QApplication>
#include <QPushButton>
#include <QThreadPool>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QIcon>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

// Роль елемента списку: true, якщо замість справжньої іконки поки що стоїть заглушка
static constexpr int kPlaceholderRole = Qt::UserRole + 1;
static fs::path configPath() { return core::rootDir() / "config.json"; }

// Шлях -> QString без втрати не-ASCII символів (на Windows path::string() дає ANSI-кодування)
static QString qpath(const fs::path& p) { return QString::fromStdString(core::u8(p)); }

static QString T(i18n::Key k) { return i18n::tr(k); }
static std::string TS(i18n::Key k) { return i18n::tr(k).toStdString(); }
static std::string TSA(i18n::Key k, const QString& a) { return i18n::tr(k).arg(a).toStdString(); }

static QString formatDuration(qint64 secs) {
    using namespace i18n;
    if (secs <= 0) return T(DurZero);
    if (secs < 60) return T(DurLess);
    const qint64 h = secs / 3600, m = (secs % 3600) / 60;
    return h > 0 ? T(DurHM).arg(h).arg(m) : T(DurM).arg(m);
}

static QString formatCount(long long n) {
    using namespace i18n;
    if (n >= 1000000) return QString::number(n / 1000000.0, 'f', 1) + " " + T(CountM);
    if (n >= 1000) return QString::number(n / 1000.0, 'f', 1) + " " + T(CountK);
    return QString::number(n);
}

// Гарантована «фотографія» для кожної позиції: кольоровий квадрат із першою літерою назви.
// Замінюється справжньою іконкою/обкладинкою з Modrinth, щойно вона завантажиться.
static QIcon placeholderIcon(const QString& title) {
    const int S = 112;
    QPixmap pm(S, S);
    pm.fill(Qt::transparent);
    uint h = 0;
    for (QChar c : title) h = h * 31 + c.unicode();
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromHsl(static_cast<int>(h % 360), 140, 70));
    p.drawRoundedRect(0, 0, S, S, 22, 22);
    const QString t = title.trimmed();
    QFont f;
    f.setBold(true);
    f.setPixelSize(60);
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 235));
    p.drawText(QRect(0, 0, S, S), Qt::AlignCenter, t.isEmpty() ? QString("?") : t.left(1).toUpper());
    p.end();
    return QIcon(pm);
}

static void setBoxItems(QComboBox* b, const std::vector<std::pair<QString, QString>>& items) {
    QSignalBlocker blk(b);  // зміна підписів не має запускати новий пошук
    const int keep = std::max(0, b->currentIndex());
    b->clear();
    for (const auto& it : items) b->addItem(it.first, it.second);
    if (!items.empty()) b->setCurrentIndex(std::min<int>(keep, static_cast<int>(items.size()) - 1));
}

// ---------- Склад збірки: назви jar -> проєкти Modrinth -> іконки ----------

static std::string normName(const std::string& s) {
    std::string r;
    for (unsigned char c : s)
        if (std::isalnum(c)) r.push_back(static_cast<char>(std::tolower(c)));
    return r;
}

// "sodium-fabric-0.5.8+mc1.20.4.jar" -> "sodium";  "fabric-api-0.97.0+1.20.4.jar" -> "fabric api"
static std::string jarQuery(const std::string& file) {
    std::string stem = file.size() > 4 ? file.substr(0, file.size() - 4) : file;
    std::vector<std::string> tokens;
    std::string cur;
    for (char c : stem) {
        if (c == '-' || c == '_' || c == '+' || c == ' ' || c == '[' || c == ']' || c == '(' || c == ')') {
            if (!cur.empty()) tokens.push_back(cur), cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) tokens.push_back(cur);
    std::string q;
    for (size_t i = 0; i < tokens.size(); ++i) {
        std::string low = tokens[i];
        std::transform(low.begin(), low.end(), low.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool numeric = std::isdigit(static_cast<unsigned char>(low[0])) ||
                             (low.size() > 1 && low[0] == 'v' && std::isdigit(static_cast<unsigned char>(low[1]))) ||
                             (low.size() > 2 && low.compare(0, 2, "mc") == 0 &&
                              std::isdigit(static_cast<unsigned char>(low[2])));
        if (numeric && i > 0) break;  // далі йде версія
        if (i > 0 && (low == "fabric" || low == "quilt" || low == "forge" || low == "neoforge")) continue;
        if (!q.empty()) q += ' ';
        q += tokens[i];
    }
    return q;
}

// Обираємо результат, назва якого справді відповідає запиту (щоб не показати чужу іконку)
static int pickHit(const std::vector<core::ModHit>& r, const std::string& query) {
    const std::string nq = normName(query);
    if (nq.empty()) return -1;
    for (size_t i = 0; i < r.size(); ++i)
        if (normName(r[i].title) == nq) return static_cast<int>(i);
    for (size_t i = 0; i < r.size(); ++i) {
        const std::string nt = normName(r[i].title);
        if (nt.size() >= 3 && (nt.find(nq) != std::string::npos ||
                               (nt.size() >= 4 && nq.find(nt) != std::string::npos)))
            return static_cast<int>(i);
    }
    return -1;
}

static void packWorker(Shared* s, int gen, std::string slug) {
    auto alive = [s, gen] { return s->pack.generation.load() == gen; };
    auto cb = [s](const std::string& id, const std::string& path) {
        std::lock_guard<std::mutex> lk(s->im);
        s->icons[id] = path;
        s->iconsDirty = true;
    };
    try {
        core::Profile prof;
        if (!core::loadProfile(slug, prof)) return;

        std::vector<std::string> files;
        std::error_code ec;
        const fs::path dir = prof.dir / "mods";
        if (fs::exists(dir, ec))
            for (const auto& e : fs::directory_iterator(dir, ec))
                if (e.is_regular_file() && e.path().extension() == ".jar")
                    files.push_back(e.path().filename().string());
        std::sort(files.begin(), files.end());
        {
            std::lock_guard<std::mutex> lk(s->pack.m);
            if (!alive()) return;
            s->pack.slug = slug;
            s->pack.files = files;
            s->pack.hitIndex.assign(files.size(), -1);
            s->pack.hits.clear();
            s->pack.coverId.clear();
        }
        s->pack.dirty = true;

        // An installed modpack has a stable project ID, even after a rename.
        // A custom instance has no remote cover and stays local.
        if (!prof.projectId.empty()) try {
            core::ModHit cover;
            cover.projectId=prof.projectId;
            if (core::cachedIcon(prof.projectId).empty()) {
                auto project=core::json::parse(core::httpGet("https://api.modrinth.com/v2/project/"+
                                                 core::urlEncode(prof.projectId)));
                if (project["icon_url"].is_string()) cover.iconUrl=project["icon_url"].get<std::string>();
            }
            {
                std::lock_guard<std::mutex> lk(s->pack.m);
                if (!alive()) return;
                s->pack.coverId=cover.projectId;
            }
            s->pack.dirty=true;
            core::fetchIcons({cover},cb);
        } catch (...) {
        }

        // Іконка кожного мода збірки
        for (size_t i = 0; i < files.size(); ++i) {
            if (!alive()) return;
            const std::string q = jarQuery(files[i]);
            if (q.empty()) continue;
            try {
                core::SearchParams p;
                p.projectType = "mod";
                p.loader = core::loaderSlug(prof.loader);
                p.versions = {prof.mcVersion};
                p.query = q;
                p.index = "relevance";
                auto r = core::searchProjects(p);
                const int k = pickHit(r, q);
                if (k < 0) continue;
                {
                    std::lock_guard<std::mutex> lk(s->pack.m);
                    if (!alive()) return;
                    s->pack.hits.push_back(r[k]);
                    s->pack.hitIndex[i] = static_cast<int>(s->pack.hits.size()) - 1;
                }
                s->pack.dirty = true;
                bool have;
                {
                    std::lock_guard<std::mutex> lk(s->im);
                    have = s->icons.count(r[k].projectId) > 0;
                }
                if (!have) {
                    std::vector<core::ModHit> one{r[k]};
                    core::fetchIcons(one, cb);
                }
            } catch (...) {
            }
        }

        std::lock_guard<std::mutex> lk(s->pack.m);
        if (alive() && s->pack.slug == slug) {
            PackView::Cached c;
            c.files = s->pack.files;
            c.hitIndex = s->pack.hitIndex;
            c.hits = s->pack.hits;
            c.coverId = s->pack.coverId;
            s->pack.cache[slug] = std::move(c);
        }
    } catch (...) {
    }
}

// ---------- Вікно ----------

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), sh(*new Shared) {
    ui->setupUi(this);
    for (auto* label:{ui->heroTitle,ui->statusLabel,ui->modStatusLabel,ui->packStatusLabel,ui->chipLast,
                     ui->modsHint,ui->logPreview,ui->packPreviewTitle,ui->packPreviewNote})
        label->setTextFormat(Qt::PlainText);

    // У нікнеймі лише латиниця, цифри та підкреслення
    ui->nickEdit->setValidator(
        new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9_]{0,16}"), this));
    ui->nickEdit->setText("Player");

    ui->modResults->setIconSize(QSize(56, 56));
    ui->packResults->setIconSize(QSize(56, 56));
    ui->packModsList->setIconSize(QSize(32, 32));

    // Мови. Назви мов пишемо рідною мовою, їх не перекладаємо.
    {
        QSignalBlocker blk(ui->languageBox);
        ui->languageBox->addItem(QString::fromUtf8("Українська"), QString("uk"));
        ui->languageBox->addItem(QString("English"), QString("en"));
    }

    // Фон: якщо поряд із проєктом лежить background.jpg, беремо його, інакше вбудований bg.jpg
#ifndef CYBER_INTEL_UI
    const QString customBg = qpath(core::projectDir() / "background.jpg");
    if (!bgSource.load(customBg)) bgSource.load(":/bg.jpg");
    rebuildBackground();
#endif
    setupExtras();
#ifdef CYBER_INTEL_UI
    setupIntelUi();
#endif
    fillCombos();
    loadConfig();
    retranslateUi();  // підписи, категорії, сортування; індекси з конфігу зберігаються

    // Кнопки лівої панелі перемикають сторінки
    connect(ui->navPlay, &QToolButton::clicked, this, [this] { ui->stack->setCurrentIndex(0); });
#ifdef CYBER_INTEL_UI
    connect(ui->navMods,&QToolButton::clicked,this,[this]{openLibrary(0,true);});
    connect(ui->navPacks,&QToolButton::clicked,this,[this]{openLibrary(1,true);});
#else
    connect(ui->navMods, &QToolButton::clicked, this, [this] { ui->stack->setCurrentIndex(1); });
    connect(ui->navPacks, &QToolButton::clicked, this, [this] { ui->stack->setCurrentIndex(2); });
#endif
    connect(ui->navSettings, &QToolButton::clicked, this, [this] { ui->stack->setCurrentIndex(3); });
    connect(ui->navLog, &QToolButton::clicked, this, [this] { ui->stack->setCurrentIndex(4); });

    // Прев'ю збірки: з каталогу (обкладинка) або встановленої (обкладинка + моди з іконками)
    connect(ui->packResults, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur) {
        if (!cur) return;
        previewInstalled = false;
        ++sh.pack.generation;  // зупиняє пошук іконок для попередньої збірки
        ui->packModsList->clear();
        updatePackPreview();
    });
    connect(ui->installedPacks, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur) {
        ui->packModsList->clear();
        if (!cur) {
            previewInstalled = false;
            ++sh.pack.generation;
        } else {
            previewInstalled = true;
            startPackResolve(cur->data(Qt::UserRole).toString().toStdString());
        }
        updatePackPreview();
    });

    ui->pathLabel->setText(QDir::toNativeSeparators(qpath(core::rootDir())));

    connect(&timer, &QTimer::timeout, this, &MainWindow::pollStatus);
    ui->logView->setMaximumBlockCount(3000);
    timer.start(100);

    loadVersionsAsync();
    if (checkUpdates && core::testRoot.empty()) QTimer::singleShot(2500,this,[this]{ checkRelease(true); });
}

void MainWindow::closeEvent(QCloseEvent* event) {
#ifdef CYBER_INTEL_UI
    if (!desktop->jobs.empty() && !(desktop->meter && desktop->meter->cancelled)) {
        if (QMessageBox::question(this,"CyberLauncher",extras::local("Скасувати чергу й вийти?",
                "Cancel downloads and exit?"))!=QMessageBox::Yes) { event->ignore();return; }
        if (desktop->meter) {
            desktop->meter->cancelled=true;
            desktop->meter->paused=false;
            while (desktop->jobs.size()>1) desktop->jobs.pop_back();
        } else desktop->jobs.clear();
    }
#endif
    if (transferring || extraBusy || sh.packs.st.busy || sh.mods.st.busy || sh.st.busy) {
        if (loginCancel) *loginCancel = true;
        if (sh.st.busy) { core::cancelLaunch=true; core::pauseLaunch=false; }
        sh.st.setText(i18n::lang()==i18n::Lang::En ? "Waiting for background tasks…" : "Зачекай, поки завершаться фонові завдання…");
        event->ignore();
        QTimer::singleShot(400,this,[this]{ close(); });
        return;
    }
    QMainWindow::closeEvent(event);
}

MainWindow::~MainWindow() {
    saveConfig();
    core::g_cancel = true;
    if (loginCancel) *loginCancel = true;
    QThreadPool::globalInstance()->waitForDone();
    if (worker.joinable()) worker.join();
    delete ui;
}

QString MainWindow::currentVersionId() const { return ui->versionBox->currentData().toString(); }

core::Loader MainWindow::currentLoader() const {
    const auto id=currentVersionId();
    if (id.startsWith("pack:")) {
        return static_cast<core::Loader>(ui->versionBox->currentData(Qt::UserRole+1).toInt());
    }
    return static_cast<core::Loader>(std::clamp(ui->loaderBox->currentIndex(),0,3));
}

// Куди ставити моди для обраної версії або збірки
bool MainWindow::currentTarget(Target& t) const {
    const QString id = currentVersionId();
    if (id.isEmpty()) return false;
    if (id.startsWith("pack:")) {
        core::Profile p;
        if (!core::loadProfile(id.mid(5).toStdString(), p)) return false;
        t.mc = p.mcVersion;
        t.loader = p.loader;
        t.loaderVersion = p.loaderVersion;
        t.dir = p.dir;
        t.isPack = true;
        t.packName = p.name;
        return true;
    }
    t.isPack = false;
    t.loaderVersion.clear();
    t.packName.clear();
    t.mc = id.toStdString();
    t.loader = currentLoader();
    t.dir = core::instanceDir(t.mc, t.loader);
    return true;
}

// ---------- Мова ----------

// Список категорій і сортувань: підпис залежить від мови, «слаг» для Modrinth лишається незмінним
void MainWindow::fillCombos() {
    using namespace i18n;
    setBoxItems(ui->loaderBox, {{T(LoaderVanilla), QString()}, {T(LoaderFabric), QString()}, {"Forge","forge"}, {"NeoForge","neoforge"}});
    setBoxItems(ui->modCategoryBox, {
        {T(CatAll), ""},
        {T(CatOptimization), "optimization"}, {T(CatUtility), "utility"},
        {T(CatAdventure), "adventure"},       {T(CatMagic), "magic"},
        {T(CatTechnology), "technology"},     {T(CatDecoration), "decoration"},
        {T(CatWorldgen), "worldgen"},         {T(CatLibrary), "library"},
        {T(CatMechanics), "game-mechanics"},  {T(CatMobs), "mobs"},
        {T(CatEquipment), "equipment"},       {T(CatFood), "food"},
        {T(CatStorage), "storage"},           {T(CatTransport), "transportation"},
        {T(CatManagement), "management"},     {T(CatEconomy), "economy"},
        {T(CatSocial), "social"},             {T(CatMinigame), "minigame"},
        {T(CatCursed), "cursed"}});
    const std::vector<std::pair<QString, QString>> sorts = {
        {T(SortPopular), "downloads"}, {T(SortRelevance), "relevance"},
        {T(SortNewest), "newest"},     {T(SortUpdated), "updated"}};
    setBoxItems(ui->modSortBox, sorts);
    setBoxItems(ui->packSortBox, sorts);
}

void MainWindow::retranslateUi() {
    using namespace i18n;
    // Бокова панель
    ui->navPlay->setText(T(NavPlay));         ui->navPlay->setToolTip(T(NavPlay));
    ui->navMods->setText(T(NavMods));         ui->navMods->setToolTip(T(NavMods));
    ui->navPacks->setText(T(NavPacks));       ui->navPacks->setToolTip(T(NavPacks));
    ui->navSettings->setText(T(NavSettings)); ui->navSettings->setToolTip(T(NavSettings));
    ui->navLog->setText(T(NavLog));           ui->navLog->setToolTip(T(NavLog));

    // Головна
    ui->nickCaption->setText(T(NickCaption));
    ui->chipJava->setText(T(ChipJava));
    ui->versionCaption->setText(T(VersionCaption));
    ui->loaderCaption->setText(T(LoaderCaption));
    fillCombos();

    // Моди
    ui->modsTitle->setText(T(NavMods));
    ui->modSearchEdit->setPlaceholderText(T(ModSearchPlaceholder));
    ui->modSearchButton->setText(T(Search));
    ui->modResultsCaption->setText(T(ModCatalogCaption));
    ui->modMoreButton->setText(T(ShowMore));
    ui->modInstallButton->setText(T(Install));
    ui->modInstalledCaption->setText(T(ModInstalledCaption));
    ui->modRemoveButton->setText(T(RemoveSelected));
    ui->modToggleButton->setText(T(ToggleMod));
    updateModsHint();

    // Збірки
    ui->packsTitle->setText(T(NavPacks));
    ui->packsHint->setText(T(PacksHint));
    ui->packSearchEdit->setPlaceholderText(T(PackSearchPlaceholder));
    ui->packSearchButton->setText(T(Search));
    ui->packResultsCaption->setText(T(PackCatalogCaption));
    ui->packMoreButton->setText(T(ShowMore));
    ui->packInstallButton->setText(T(InstallPack));
    ui->packInstalledCaption->setText(T(PackInstalledCaption));
    ui->packRemoveButton->setText(T(RemovePack));
    ui->packModsCaption->setText(T(PackModsCaption));
    updatePackPreview();

    // Налаштування та журнал
    ui->settingsTitle->setText(T(NavSettings));
    ui->ramCaption->setText(T(RamCaption));
    ui->ramHint->setText(T(RamHint));
    ui->versionsCaption->setText(T(VersionsCaption));
    ui->snapshotsCheck->setText(T(Snapshots));
    ui->refreshButton->setText(T(RefreshList));
    ui->filesCaption->setText(T(FilesCaption));
    ui->openFolderButton->setText(T(OpenFolder));
    ui->recentCaption->setText(T(RecentCaption));
    ui->languageCaption->setText(T(LangCaption));
    ui->languageHint->setText(T(LangHint));
    ui->logTitle->setText(T(NavLog));
    translateExtras();
    // Решту (чіпи, кнопка «ГРАТИ», статуси) pollStatus() переписує сам кожні 100 мс
}

void MainWindow::updateModsHint() {
    using namespace i18n;
    Target t;
    if (!currentTarget(t)) {
        ui->modsHint->setText(T(HintLoading));
        return;
    }
    if (contentType() != "mod") {
        ui->modsHint->setText(QString::fromStdString(t.mc+" · "+core::contentFolder(contentType())));
        return;
    }
    if (t.loader==core::Loader::Vanilla) {
        ui->modsHint->setText(i18n::lang()==i18n::Lang::En?"Select Fabric, Forge or NeoForge to install mods.":"Для модів вибери Fabric, Forge або NeoForge на головній сторінці.");
        return;
    }
    ui->modsHint->setText(
        t.isPack ? T(HintPack).arg(QString::fromStdString(t.packName), QString::fromStdString(t.mc))
                 : QString::fromStdString(t.mc+" · "+core::loaderSlug(t.loader)));
}

void MainWindow::on_languageBox_currentIndexChanged(int index) {
    if (index < 0) return;
    i18n::setLang(i18n::fromCode(ui->languageBox->itemData(index).toString()));
    retranslateUi();
    saveConfig();
}

// ---------- Налаштування ----------

void MainWindow::loadConfig() {
    try {
        std::ifstream f(configPath());
        if (!f) return;
        auto j = core::json::parse(f);
        ui->nickEdit->setText(QString::fromStdString(j.value("nick", std::string("Player"))));
        clientId = QString::fromStdString(j.value("microsoftClientId",""));
        discordId = QString::fromStdString(j.value("discordApplicationId",""));
        checkUpdates = j.value("checkUpdates",true);
        autoInstall = j.value("autoInstall",false);
        autoMods = j.value("autoMods",false);
        backgroundPath = QString::fromStdString(j.value("background",""));
        skinPath = QString::fromStdString(j.value("skin",""));
        if (j["covers"].is_object()) covers=j["covers"];
        themeIndex=std::clamp(j.value("themeIndex",0),0,3);
        shade=std::clamp(j.value("coverShade",76),35,95);
        blur=std::clamp(j.value("coverBlur",0),0,20);
        expanded=j.value("expandedSidebar",false);
        autoBackup=j.value("autoBackupWorlds",false);
#ifndef CYBER_INTEL_UI
        if (!backgroundPath.isEmpty()) {
            QPixmap custom(backgroundPath);
            if (!custom.isNull()) { bgSource=custom; rebuildBackground(); }
        }
#endif
        setAccent(QString::fromStdString(j.value("accent","#22d65f")));
        if (j["recent"].is_array()) recent=j["recent"];
        if (j["servers"].is_array()) servers=j["servers"];
        if (j["favorites"].is_object()) favorites=j["favorites"];
        if (j["daily"].is_object()) daily=j["daily"];
        if (j["notices"].is_array()) notices=j["notices"];
        if (j["statistics"].is_object()) statistics=j["statistics"];
        if (j["lastSessions"].is_object()) lastSessions=j["lastSessions"];
        wantedVersion = QString::fromStdString(j.value("version", std::string()));
        ui->snapshotsCheck->setChecked(j.value("snapshots", false));
        ui->ramSpin->setValue(j.value("ramGb", 2));
        ui->loaderBox->setCurrentIndex(j.value("loader", 0));
        playSeconds = static_cast<qint64>(j.value("playSeconds", 0LL));
        lastPlayedEpoch = static_cast<qint64>(j.value("lastPlayed", 0LL));
        lastPlayedVersion = QString::fromStdString(j.value("lastPlayedVersion", std::string()));

        i18n::setLang(i18n::fromCode(QString::fromStdString(j.value("lang", std::string("uk")))));
        QSignalBlocker blk(ui->languageBox);
        ui->languageBox->setCurrentIndex(i18n::lang() == i18n::Lang::En ? 1 : 0);
    } catch (...) {
    }
}

void MainWindow::saveConfig() {
    try {
        QString ver = currentVersionId();
        if (ver.isEmpty()) ver = wantedVersion;
        core::json j = {{"nick", ui->nickEdit->text().toStdString()},
                        {"version", ver.toStdString()},
                        {"snapshots", ui->snapshotsCheck->isChecked()},
                        {"ramGb", ui->ramSpin->value()},
                        {"loader", ui->loaderBox->currentIndex()},
                        {"lang", std::string(i18n::code(i18n::lang()))},
                        {"playSeconds", static_cast<long long>(playSeconds)},
                        {"lastPlayed", static_cast<long long>(lastPlayedEpoch)},
                        {"lastPlayedVersion", lastPlayedVersion.toStdString()}};
        fs::create_directories(configPath().parent_path());
        j["microsoftClientId"]=clientId.toStdString();
        j["discordApplicationId"]=discordId.toStdString();
        j["checkUpdates"]=checkUpdates;
        j["autoMods"]=autoMods;
        j["autoInstall"]=autoInstall;
        j["covers"]=covers;
        j["themeIndex"]=themeIndex;
        j["coverShade"]=shade;
        j["coverBlur"]=blur;
        j["expandedSidebar"]=expanded;
        j["autoBackupWorlds"]=autoBackup;
        j["background"]=backgroundPath.toStdString();
        j["skin"]=skinPath.toStdString();
        j["accent"]=accent.toStdString();
        j["servers"]=servers;
        j["recent"]=recent;
        j["statistics"]=statistics;
        j["favorites"]=favorites;
        j["daily"]=daily;
        j["notices"]=notices;
        j["lastSessions"]=lastSessions;
        core::saveJson(configPath(),j);
    } catch (...) {
    }
}

// ---------- Версії та збірки у списку ----------

void MainWindow::loadVersionsAsync() {
    if (!core::testRoot.empty()) {
        sh.versions={{"1.21.1","release",""}};
        sh.state=1;
        return;
    }
    sh.state = 0;
    Shared* s = &sh;
    std::thread([s] {
        try {
            auto v = core::fetchVersions();
            std::lock_guard<std::mutex> lk(s->m);
            s->versions = std::move(v);
            s->state = 1;
        } catch (const std::exception& e) {
            s->st.log(TSA(i18n::VersionsFail, QString::fromUtf8(e.what())));
            s->state = 2;
        }
    }).detach();
}

void MainWindow::fillVersionBox(const QString& forceId) {
    QString keep = currentVersionId();
    if (keep.isEmpty()) keep = wantedVersion;
    if (!forceId.isEmpty()) keep = forceId;

    QSignalBlocker changing(ui->versionBox);
    ui->versionBox->clear();
    const bool snaps = ui->snapshotsCheck->isChecked();
    int select = -1, firstRelease = -1;

    // Встановлені збірки йдуть першими: це «модові версії»
    for (const auto& p : core::listProfiles()) {
        const QString id = "pack:" + QString::fromStdString(p.slug);
        ui->versionBox->addItem(QString::fromUtf8("★ ") + QString::fromStdString(p.name) + " (" +
                                    QString::fromStdString(p.mcVersion) + ")",
                                id);
        const int idx=ui->versionBox->count()-1;
        ui->versionBox->setItemData(idx,int(p.loader),Qt::UserRole+1);
        ui->versionBox->setItemData(idx,QString::fromStdString(p.name),Qt::UserRole+2);
        ui->versionBox->setItemData(idx,QString::fromStdString(p.mcVersion),Qt::UserRole+3);
        ui->versionBox->setItemData(idx,p.ramGb,Qt::UserRole+4);
        if (id == keep) select = idx;
    }
    {
        std::lock_guard<std::mutex> lk(sh.m);
        for (const auto& v : sh.versions) {
            if (!snaps && v.type != "release") continue;
            QString id = QString::fromStdString(v.id);
            QString label = id;
            if (v.type != "release") label += "  (" + QString::fromStdString(v.type) + ")";
            ui->versionBox->addItem(label, id);
            int idx = ui->versionBox->count() - 1;
            if (firstRelease < 0 && v.type == "release") firstRelease = idx;
            if (id == keep) select = idx;
        }
    }
    if (select < 0) select = firstRelease >= 0 ? firstRelease : (ui->versionBox->count() > 0 ? 0 : -1);
    ui->versionBox->setCurrentIndex(select);
#ifdef CYBER_INTEL_UI
    rebuildRail();
    fillDiscoverVersions();
#endif
}

// ---------- Кнопки (Qt підключає їх за назвою) ----------

void MainWindow::on_snapshotsCheck_toggled(bool) {
    if (versionsShown) fillVersionBox();
}

void MainWindow::on_refreshButton_clicked() {
    versionsShown = false;
    loadVersionsAsync();
}

void MainWindow::on_openFolderButton_clicked() {
    fs::create_directories(core::rootDir());
    QDesktopServices::openUrl(QUrl::fromLocalFile(qpath(core::rootDir())));
}

int MainWindow::instanceRam() const {
    const int custom=ui->versionBox->currentData(Qt::UserRole+4).toInt();
    return custom>0 ? custom : ui->ramSpin->value();
}

void MainWindow::on_playButton_clicked() { launchGame({}); }

void MainWindow::launchGame(const QString& world,const QString& server,bool checked) {
    if (!canStartGame()) return;
    if (!account.name.empty() && !account.active()) {
        QMessageBox::information(this,"Microsoft",i18n::lang()==i18n::Lang::En?"Session expired. Sign in again.":"Сеанс завершився. Увійди ще раз.");
        account={}; ui->nickEdit->setReadOnly(false); translateExtras();
        return;
    }
    const QString nick = ui->nickEdit->text().trimmed();
    const QString id = currentVersionId();
    if (nick.isEmpty() || id.isEmpty()) return;
#ifdef CYBER_INTEL_UI
    if (!checked && currentLoader()!=core::Loader::Vanilla) {
        runPreflight(world,server);
        return;
    }
#endif
    saveConfig();

    std::string mcId = id.toStdString();
    core::Loader loader = currentLoader();
    fs::path instanceOverride;
    std::string loaderVersion;
    if (id.startsWith("pack:")) {
        core::Profile p;
        if (!core::loadProfile(id.mid(5).toStdString(), p)) {
            sh.st.log(TS(i18n::PackNotFound));
            return;
        }
        mcId = p.mcVersion;
        instanceOverride = p.dir;
        loaderVersion = p.loaderVersion;
        loader = p.loader;
        launchedVersion = QString::fromStdString(p.name);
    } else {
        launchedVersion = id + " · " + QString::fromLatin1(core::loaderSlug(loader));
    }

    core::VersionInfo chosen;
    {
        std::lock_guard<std::mutex> lk(sh.m);
        for (const auto& v : sh.versions)
            if (v.id == mcId) chosen = v;
    }
    if (chosen.id.empty()) {
        sh.st.log(TSA(i18n::VersionNotFound, QString::fromStdString(mcId)));
        return;
    }

    if (worker.joinable()) worker.join();
    runningId = id;
    runningLoader = int(loader);
    currentTarget(runningTarget);
    core::launchBytes=0;
    core::pauseLaunch=false;
    core::cancelLaunch=false;
    sh.st.javaMajor=0;
    sh.st.exitCode=0;
    sh.st.busy = true;
    sh.st.progress = 0.f;

    Shared* s = &sh;
    const std::string nickStd = nick.toStdString();
    const int ram = instanceRam();
    worker = std::thread([s, chosen, nickStd, ram, loader, instanceOverride, loaderVersion, user=account,
                          backup=autoBackup,instance=runningTarget.dir,world=world.toStdString(),server=server.toStdString()] {
        try {
            if (backup && !instance.empty() && fs::is_directory(instance/"saves") && !fs::is_empty(instance/"saves")) {
                s->st.log(i18n::lang()==i18n::Lang::En?"Backing up worlds…":"Копіюю світи…");
                const auto path=core::backupWorlds(core::rootDir(),instance);
                s->st.log("Backup · "+core::u8(path));
                if (core::cancelLaunch) throw std::runtime_error("Запуск скасовано");
            }
            core::installAndRun(chosen, nickStd, ram, loader, s->st, instanceOverride, loaderVersion, user, world, server);
        } catch (const std::exception& e) {
            s->st.log(TSA(i18n::Error, QString::fromUtf8(e.what())));
        }
        s->st.busy = false;
    });
}

// ---------- Каталог: пошук ----------

void MainWindow::startSearch(Catalog& c, const core::SearchParams& p, bool append) {
    if (c.st.busy || extraBusy || sh.state!=1) return;
#ifdef CYBER_INTEL_UI
    if (!core::testRoot.empty() && qEnvironmentVariableIsEmpty("CYBER_PREVIEW_DIR")) return;
    auto& panel=&c==&sh.mods?desktop->modBrowser:desktop->packBrowser;
    panel.pending=false;
#else
    if (!core::testRoot.empty()) return;
#endif
    if (!append) {
        c.ready=false;
        if (&c==&sh.mods) {
            modsRequested=true;
            ui->modResults->clear();
            modHasMore=false;
        } else {
            packsRequested=true;
            ui->packResults->clear();
            packHasMore=false;
        }
    }
    c.querying=true;
    c.st.busy = true;
    c.st.setText(TS(i18n::Searching));
    Shared* s = &sh;
    Catalog* cp = &c;
    std::thread([s, cp, p, append] {
        std::vector<core::ModHit> forIcons;
        try {
            core::SearchPage page;
#ifdef CYBER_INTEL_UI
            const QUrl link(QString::fromStdString(p.query),QUrl::StrictMode);
            if (link.scheme()=="https" && (link.host()=="modrinth.com" || link.host()=="www.modrinth.com")) {
                const auto parts=link.path().split('/',Qt::SkipEmptyParts);
                if (parts.size()!=2 || parts.first().toStdString()!=p.projectType ||
                    !QRegularExpression("^[a-zA-Z0-9_-]{1,96}$").match(parts.last()).hasMatch())
                    throw std::runtime_error("Встав посилання на сторінку проєкту у відповідному каталозі.");
                auto item=core::json::parse(core::httpGet("https://api.modrinth.com/v2/project/"+parts.last().toStdString()));
                if (item.at("project_type")!=p.projectType) throw std::runtime_error("Перевір тип проєкту");
                item["project_id"]=item.at("id");
                item["date_modified"]=item.value("updated","");
                page=core::parseSearchPage({{"hits",core::json::array({item})}});
            } else
#endif
            page=core::searchPage(p);
            auto& hits=page.hits;
            forIcons = hits;
            const size_t n = hits.size();
            {
                std::lock_guard<std::mutex> lk(cp->m);
                cp->hits = std::move(hits);
                cp->append = append;
                cp->total=page.total;
            }
            if (n == 0)
                cp->st.setText(TS(append ? i18n::AllResults : i18n::NothingFound));
            else
                cp->st.setText(i18n::tr(append ? i18n::Added : i18n::Found)
                                   .arg(static_cast<qulonglong>(n))
                                   .toStdString());
            cp->ready = true;
        } catch (const std::exception& e) {
            cp->st.setText(TSA(i18n::Error, QString::fromUtf8(e.what())));
        }
        cp->querying=false;
        cp->st.busy = false;
        try {
            core::fetchIcons(forIcons, [s](const std::string& id, const std::string& path) {
                std::lock_guard<std::mutex> lk(s->im);
                s->icons[id] = path;
                s->iconsDirty = true;
            });
        } catch (...) {
        }
    }).detach();
}

void MainWindow::runModSearch(bool append) {
    Target t;
    if (!currentTarget(t)) return;
    core::SearchParams p;
    p.projectType = contentType();
    p.loader = p.projectType=="mod" ? core::loaderSlug(t.loader) : "";
    if (p.projectType=="mod" && t.loader==core::Loader::Vanilla) p.loader="fabric";
    p.versions = {t.mc};
    p.query = ui->modSearchEdit->text().trimmed().toStdString();
    p.category = ui->modCategoryBox->currentData().toString().toStdString();
    p.index = ui->modSortBox->currentData().toString().toStdString();
    p.offset = append ? ui->modResults->count() : 0;
#ifdef CYBER_INTEL_UI
    auto& panel=desktop->modBrowser;
    if (append && !sh.mods.st.busy) panel.offset+=panel.limit->currentText().toInt();
    panel.apply(p);
    append=false;
#endif
    startSearch(sh.mods, p, append);
}

core::Loader MainWindow::modpackLoader() const {
    if (packFilter) return static_cast<core::Loader>(packFilter->currentIndex()+1);
    return currentLoader()==core::Loader::Vanilla ? core::Loader::Fabric : currentLoader();
}

void MainWindow::runPackSearch(bool append) {
    core::SearchParams p;
    p.projectType = "modpack";
    p.loader = core::loaderSlug(modpackLoader());
    {
        std::lock_guard<std::mutex> lk(sh.m);
        for (const auto& v : sh.versions)
            if (v.type == "release") p.versions.push_back(v.id);
    }
    p.query = ui->packSearchEdit->text().trimmed().toStdString();
    p.index = ui->packSortBox->currentData().toString().toStdString();
    p.offset = append ? ui->packResults->count() : 0;
#ifdef CYBER_INTEL_UI
    auto& panel=desktop->packBrowser;
    if (append && !sh.packs.st.busy) panel.offset+=panel.limit->currentText().toInt();
    panel.apply(p);
    append=false;
#endif
    startSearch(sh.packs, p, append);
}

void MainWindow::on_modSearchButton_clicked() { runModSearch(false); }
void MainWindow::on_modSearchEdit_returnPressed() { runModSearch(false); }
void MainWindow::on_modCategoryBox_currentIndexChanged(int) { if (onlineMods && modsRequested) runModSearch(false); }
void MainWindow::on_modSortBox_currentIndexChanged(int) {
#ifdef CYBER_INTEL_UI
    if (desktop) desktop->modBrowser.offset=0;
#endif
    if (onlineMods && modsRequested) runModSearch(false);
}
void MainWindow::on_modMoreButton_clicked() { runModSearch(true); }

void MainWindow::on_packSearchButton_clicked() { runPackSearch(false); }
void MainWindow::on_packSearchEdit_returnPressed() { runPackSearch(false); }
void MainWindow::on_packSortBox_currentIndexChanged(int) {
#ifdef CYBER_INTEL_UI
    if (desktop) desktop->packBrowser.offset=0;
#endif
    if (onlinePacks && packsRequested) runPackSearch(false);
}
void MainWindow::on_packMoreButton_clicked() { runPackSearch(true); }

// Показує результати пошуку у списку. Повертає true, якщо список змінився.
// Кожна позиція одразу отримує іконку-заглушку; справжню картинку підставляє applyIcons().
bool MainWindow::fillCatalog(Catalog& c, QListWidget* list, bool& hasMore) {
    if (!c.ready.exchange(false)) return false;
    std::lock_guard<std::mutex> lk(c.m);
    if (!c.append) list->clear();
    for (const auto& h : c.hits) {
        const QString title = QString::fromStdString(h.title);
#ifdef CYBER_INTEL_UI
        auto* it=new QListWidgetItem(desktopui::projectAvatar(title),title);
#else
        QString desc = QString::fromStdString(h.description);
        if (desc.size() > 120) desc = desc.left(117) + "...";
        auto* it = new QListWidgetItem(placeholderIcon(title),
                                       title + "\n" + desc + "\n" +
                                           T(i18n::Downloads).arg(formatCount(h.downloads)));
#endif
        it->setData(Qt::UserRole, QString::fromStdString(h.projectId));
        it->setData(kPlaceholderRole, true);
#ifdef CYBER_INTEL_UI
        it->setSizeHint(QSize(0,136));
        list->addItem(it);
        mountProject(list,it,h);
#else
        it->setSizeHint(QSize(0, 84));
        list->addItem(it);
#endif
    }
#ifdef CYBER_INTEL_UI
    auto& panel=list==ui->packResults?desktop->packBrowser:desktop->modBrowser;
    panel.total=c.total;
    hasMore=list->count()>0 && panel.offset+list->count()<c.total;
    list->scrollToTop();
#else
    hasMore = c.hits.size() >= 20;
#endif
    return true;
}

// Підставляє завантажені іконки у списки (замінює заглушки)
void MainWindow::applyIcons(QListWidget* list) {
    std::lock_guard<std::mutex> lk(sh.im);
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem* it = list->item(i);
        if (!it->data(kPlaceholderRole).toBool() && !it->icon().isNull()) continue;  // вже справжня
        auto f = sh.icons.find(it->data(Qt::UserRole).toString().toStdString());
        if (f == sh.icons.end()) continue;
#ifdef CYBER_INTEL_UI
        QPixmap pm=QPixmap::fromImage(desktopui::readProjectIcon(QString::fromStdString(f->second)));
#else
        QPixmap pm(QString::fromStdString(f->second));
#endif
        if (pm.isNull()) continue;
        it->setIcon(QIcon(pm));
        it->setData(kPlaceholderRole, false);
#ifdef CYBER_INTEL_UI
        if (list==ui->modResults || list==ui->packResults) {
            if (auto* w=list->itemWidget(it))
                static_cast<desktopui::ProjectCard*>(w)->setArtwork(it->icon());
        }
#endif
    }
}

// Коли відкрито сторінку каталогу, одразу показуємо найпопулярніше
void MainWindow::ensureCatalogs() {
    if (!core::testRoot.empty() || sh.state != 1 || extraBusy || sh.st.busy) return;
    const int page = ui->stack->currentIndex();
    if (page == 1 && onlineMods && !modsRequested && !sh.mods.st.busy) {
        Target t;
        if (currentTarget(t)) {
            modsRequested = true;
            runModSearch(false);
        }
    }
    if (page == 2 && onlinePacks && !packsRequested && !sh.packs.st.busy) {
        packsRequested = true;
        runPackSearch(false);
    }
}

// ---------- Моди: встановлення та видалення ----------

void MainWindow::on_modInstallButton_clicked() {
    QListWidgetItem* item = ui->modResults->currentItem();
    Target t;
    if (!item || sh.mods.st.busy || sh.packs.st.busy || sh.st.busy || sh.st.gameRunning || !currentTarget(t)) return;
    const std::string projectId = item->data(Qt::UserRole).toString().toStdString();
    if (projectId.empty()) return;
    if (extraBusy) return;
    installProject(projectId,t,contentType());
}

void MainWindow::installProject(const std::string& projectId, const Target& t, const std::string& kind) {
    if (locked() || (kind=="mod" && t.loader==core::Loader::Vanilla)) return;
#ifdef CYBER_INTEL_UI
    enqueue(QString::fromStdString(projectId),QString::fromStdString(projectId+core::u8(t.dir)),[t,kind,projectId](core::Status& status){
        const auto dir=t.dir/core::contentFolder(kind);
        if (kind=="mod") {
            core::installMod(projectId,t.mc,t.loader,dir,status);
        } else core::installExtra(projectId,t.mc,dir);
        return std::string();
    });
#else
    const auto dir=t.dir/core::contentFolder(kind);
    sh.mods.st.busy=true;
    sh.mods.st.setText(TS(i18n::Installing));
    Shared* s=&sh;
    std::thread([s,t,dir,projectId,kind] {
        try {
            if (kind=="mod") {
                core::installMod(projectId,t.mc,t.loader,dir,s->mods.st);
            } else core::installExtra(projectId,t.mc,dir);
            s->mods.st.setText(kind=="mod"?TS(i18n::ModInstalled):core::contentFolder(kind)+" ✓");
            s->installedDirty=true;
        } catch (const std::exception& e) {
            s->mods.st.setText(TSA(i18n::Error,QString::fromUtf8(e.what())));
        }
        s->mods.st.busy=false;
    }).detach();
#endif
}

#ifdef CYBER_INTEL_UI
void MainWindow::archiveAddon(const fs::path& path,bool mod) {
    try {
        if (!fs::is_regular_file(fs::symlink_status(path)) || fs::is_symlink(path.parent_path()) || fs::is_symlink(path.parent_path().parent_path()))
            throw std::runtime_error("File unavailable");
        const auto dest=core::uniqueBackup(core::rootDir(),"addons");
        fs::rename(path,dest/path.filename());
        if (mod) core::logMod(path,"archive",dest);
        sh.st.log("Archive · "+core::u8(dest));
        sh.mods.st.setText(i18n::lang()==i18n::Lang::En?"Moved to backups":"Перенесено в backups");
    } catch (const std::exception& e) { sh.mods.st.setText(e.what()); }
}
#endif

void MainWindow::on_modRemoveButton_clicked() {
    QListWidgetItem* item = ui->installedList->currentItem();
    Target t;
    if (!item || item->isHidden() || transferring || extraBusy || !currentTarget(t) || sh.st.busy || sh.st.gameRunning ||
        sh.mods.st.busy || sh.packs.st.busy) return;
    const auto path=t.dir / core::contentFolder(contentType()) / fs::u8path(item->text().toStdString());
#ifdef CYBER_INTEL_UI
    archiveAddon(path,contentType()=="mod");
#else
    std::error_code ec;
    const bool removed = fs::remove(path, ec);
    sh.mods.st.setText(TS(ec || !removed ? i18n::ModRemoveFail : i18n::ModRemoved));
#endif
    refreshInstalledList();
    previousContext.clear();
}

void MainWindow::on_modToggleButton_clicked() {
    auto* item = ui->installedList->currentItem();
    Target t;
    if (!item || item->isHidden() || transferring || extraBusy || !currentTarget(t) || sh.st.busy || sh.st.gameRunning ||
        sh.mods.st.busy || sh.packs.st.busy) return;
    try {
        auto name = modstate::toggle(t.dir / "mods", fs::u8path(item->text().toStdString()));
        sh.mods.st.setText(TS(modstate::disabled(name) ? i18n::ModDisabled : i18n::ModEnabled));
        refreshInstalledList();
        const auto matches=ui->installedList->findItems(qpath(name),Qt::MatchExactly);
        if (!matches.empty() && !matches.first()->isHidden()) ui->installedList->setCurrentItem(matches.first());
        previousContext.clear();
    } catch (const std::exception& e) {
        sh.mods.st.setText(TSA(i18n::Error, QString::fromUtf8(e.what())));
    }
}

void MainWindow::refreshInstalledList() {
#ifdef CYBER_INTEL_UI
    refreshModIndex();
#endif
    auto* selected=ui->installedList->currentItem();
    const auto keep=selected?selected->text():QString();
    ui->installedList->clear();
#ifdef CYBER_INTEL_UI
    filterLocal();
#endif
    Target t;
    if (!currentTarget(t)) return;
    const fs::path dir = t.dir / core::contentFolder(contentType());
    std::error_code ec;
    if (!fs::exists(dir, ec)) return;
    std::vector<fs::path> names;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (!e.is_symlink(ec) && e.is_regular_file(ec) && (contentType()=="mod"?modstate::supported(e.path()):e.path().extension()==".zip")) names.push_back(e.path().filename());
    std::sort(names.begin(), names.end());
    for (const auto& n : names) {
        auto text=qpath(n);
        ui->installedList->addItem(text);
        if (keep==text) ui->installedList->setCurrentRow(ui->installedList->count()-1);
    }
#ifdef CYBER_INTEL_UI
    filterLocal();
    if (!onlineMods) loadLocalAvatars();
#endif
}

// ---------- Збірки: встановлення та видалення ----------

void MainWindow::on_packInstallButton_clicked() {
    QListWidgetItem* item = ui->packResults->currentItem();
    if (!item || locked()) return;
    const std::string projectId = item->data(Qt::UserRole).toString().toStdString();
    if (projectId.empty()) return;

    sh.packs.st.busy = true;
    sh.packs.st.progress = 0.f;
    sh.packs.st.setText(TS(i18n::InstallingPack));
    Shared* s = &sh;
    std::string requested;
#ifdef CYBER_INTEL_UI
    requested=desktop->packBrowser.version->currentData().toString().toStdString();
#endif
    std::thread([s, projectId, loader=modpackLoader(),requested] {
        try {
            const std::string slug = core::installModpack(projectId, s->packs.st,loader==core::Loader::Vanilla?core::Loader::Fabric:loader,requested);
            {
                std::lock_guard<std::mutex> lk(s->pm);
                s->newPack = slug;
            }
            s->profilesDirty = true;
            s->packs.st.setText(TS(i18n::PackInstalled));
        } catch (const std::exception& e) {
            s->packs.st.setText(TSA(i18n::Error, QString::fromUtf8(e.what())));
        }
        s->packs.st.busy = false;
    }).detach();
}

void MainWindow::on_packRemoveButton_clicked() {
    if (locked()) return;
    QListWidgetItem* item = ui->installedPacks->currentItem();
    if (!item) return;
    const QString slug = item->data(Qt::UserRole).toString();
    const auto answer = QMessageBox::question(
        this, T(i18n::RemovePackTitle), T(i18n::RemovePackQ).arg(item->text().section("  ·  ", 0, 0)),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    if (locked()) return;
    try {
        auto path = core::archiveProfile(core::rootDir(),slug.toStdString());
        sh.st.log("Archive · "+core::u8(path));
    } catch (const std::exception& e) {
        QMessageBox::warning(this,"CyberLauncher",QString::fromUtf8(e.what()));
        return;
    }
    {
        std::lock_guard<std::mutex> lk(sh.pack.m);
        sh.pack.cache.erase(slug.toStdString());
    }
    sh.profilesDirty = true;
    sh.packs.st.setText(TS(i18n::PackRemoved));
}

void MainWindow::refreshInstalledPacks() {
    ui->installedPacks->clear();
    for (const auto& p : core::listProfiles()) {
        auto* it = new QListWidgetItem(QString::fromStdString(p.name) + "  ·  Minecraft " +
                                       QString::fromStdString(p.mcVersion) +
                                       (p.versionNumber.empty() ? QString() : "  ·  " + QString::fromStdString(p.versionNumber)));
        it->setData(Qt::UserRole, QString::fromStdString(p.slug));
#ifdef CYBER_INTEL_UI
        QPixmap icon;
        const auto path=core::cachedIcon(p.projectId);
        if (!path.empty()) icon=QPixmap::fromImage(desktopui::readProjectIcon(qpath(path)));
        it->setIcon(icon.isNull()?desktopui::projectAvatar(QString::fromStdString(p.name)):QIcon(icon));
        it->setSizeHint({0,60});
#endif
        ui->installedPacks->addItem(it);
    }
}

// ---------- Прев'ю збірки та іконки її модів ----------

void MainWindow::startPackResolve(const std::string& slug) {
    const int gen = ++sh.pack.generation;
    {
        std::lock_guard<std::mutex> lk(sh.pack.m);
        sh.pack.slug = slug;
        auto c = sh.pack.cache.find(slug);
        if (c != sh.pack.cache.end()) {  // вже знаємо склад: Modrinth не смикаємо
            sh.pack.files = c->second.files;
            sh.pack.hitIndex = c->second.hitIndex;
            sh.pack.hits = c->second.hits;
            sh.pack.coverId = c->second.coverId;
            sh.pack.dirty = true;
            return;
        }
        sh.pack.files.clear();
        sh.pack.hitIndex.clear();
        sh.pack.hits.clear();
        sh.pack.coverId.clear();
    }
    Shared* s = &sh;
    if (core::testRoot.empty()) std::thread(packWorker, s, gen, slug).detach();
}

// Список модів вибраної встановленої збірки. Оновлюється поступово: рядки не перестворюються,
// тож прокрутка не стрибає, а іконки з'являються по мірі знаходження.
void MainWindow::rebuildPackMods() {
    const QListWidgetItem* cur = ui->installedPacks->currentItem();
    if (!cur || !previewInstalled) {
        ui->packModsList->clear();
        ui->packModsCaption->setText(T(i18n::PackModsCaption));
        return;
    }
    const std::string slug = cur->data(Qt::UserRole).toString().toStdString();
    std::lock_guard<std::mutex> lk(sh.pack.m);
    if (sh.pack.slug != slug) return;

    QListWidget* list = ui->packModsList;
    const int n = static_cast<int>(sh.pack.files.size());
    auto fill = [&](QListWidgetItem* it, int i) {
        const int hi = sh.pack.hitIndex[i];
        const QString file = QString::fromStdString(sh.pack.files[i]);
        if (hi >= 0) {
            const QString title = QString::fromStdString(sh.pack.hits[hi].title);
            it->setText(title + "\n" + file);
            it->setData(Qt::UserRole, QString::fromStdString(sh.pack.hits[hi].projectId));
            it->setIcon(placeholderIcon(title));
        } else {
            it->setText(file);
            it->setData(Qt::UserRole, QString());
            it->setIcon(placeholderIcon(file));
        }
        it->setData(kPlaceholderRole, true);
    };
    if (list->count() != n) {
        list->clear();
        for (int i = 0; i < n; ++i) {
            auto* it = new QListWidgetItem;
            it->setSizeHint(QSize(0, 44));
            fill(it, i);
            list->addItem(it);
        }
    } else {
        for (int i = 0; i < n; ++i) {
            QListWidgetItem* it = list->item(i);
            if (sh.pack.hitIndex[i] >= 0 && it->data(Qt::UserRole).toString().isEmpty()) fill(it, i);
        }
    }
    ui->packModsCaption->setText(T(i18n::PackModsCaption) + QString(" · %1").arg(n));
}

void MainWindow::updatePackPreview() {
    QPixmap pm;
    QString title, note;
    QListWidgetItem* it = nullptr;
    if (previewInstalled && (it = ui->installedPacks->currentItem())) {
        title = it->text().section("  ·  ", 0, 0);
        const std::string slug = it->data(Qt::UserRole).toString().toStdString();
        std::string cover;
        {
            std::lock_guard<std::mutex> lk(sh.pack.m);
            if (sh.pack.slug == slug) cover = sh.pack.coverId;
        }
        if (!cover.empty()) {
            std::lock_guard<std::mutex> lk(sh.im);
            auto f = sh.icons.find(cover);
            if (f != sh.icons.end()) {
#ifdef CYBER_INTEL_UI
                pm=QPixmap::fromImage(desktopui::readProjectIcon(QString::fromStdString(f->second)));
#else
                pm.load(QString::fromStdString(f->second));
#endif
            }
        }
#ifdef CYBER_INTEL_UI
        if (pm.isNull()) pm=it->icon().pixmap(112,112);
        else it->setIcon(QIcon(pm));
#endif
        note = T(i18n::PackNoteInstalled);
    } else if ((it = ui->packResults->currentItem())) {
        title = it->text().section('\n', 0, 0);
        pm = it->icon().pixmap(112, 112);
        note = T(i18n::PackNoteCatalog);
    } else {
        note = T(i18n::PackNoteNone);
    }
    ui->packPreviewImage->setVisible(it!=nullptr);
    if (pm.isNull() && it) pm = placeholderIcon(title).pixmap(112, 112);
    if (it) ui->packPreviewImage->setPixmap(pm.scaled(112, 112, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    ui->packPreviewTitle->setText(title);
    ui->packPreviewNote->setText(note);
}

// ---------- Оновлення вікна 10 разів на секунду ----------

void MainWindow::pollStatus() {
    using namespace i18n;
    if (sh.state == 1 && !versionsShown) {
        versionsShown = true;
        sh.profilesDirty = false;
        fillVersionBox();
        if (autoMods && currentLoader()!=core::Loader::Vanilla)
            QTimer::singleShot(0,this,[this]{ if (!locked()) reviewMods(true); });
        refreshInstalledPacks();
    }
    if (versionsShown && sh.profilesDirty.exchange(false)) {
        QString np;
        {
            std::lock_guard<std::mutex> lk(sh.pm);
            if (!sh.newPack.empty()) np = "pack:" + QString::fromStdString(sh.newPack);
            sh.newPack.clear();
        }
        fillVersionBox(np);
        refreshInstalledPacks();
#ifdef CYBER_INTEL_UI
        if (!np.isEmpty() && ui->stack->currentIndex()==2) ui->navPlay->click();
        saveConfig();
#endif
    }

    const QString verId = currentVersionId();
    const bool isPack = verId.startsWith("pack:");
    const auto loader = currentLoader();
    if (isPack && ui->loaderBox->currentIndex()!=int(loader)) ui->loaderBox->setCurrentIndex(int(loader));
    ui->loaderBox->setEnabled(!transferring && !isPack && !sh.st.busy && !extraBusy && !sh.packs.st.busy && !sh.mods.st.busy);

    // Час у грі та остання гра
    const bool running = sh.st.gameRunning;
    if (running && !wasRunning) {
        sessionTimer.start();
    } else if (!running && wasRunning) {
        const auto elapsed = sessionTimer.elapsed() / 1000;
        playSeconds += elapsed;
#ifdef CYBER_INTEL_UI
        wasRunning=false;
        recordDays(QDateTime::currentSecsSinceEpoch(),elapsed);
        postNotice(extras::local("Сеанс завершено · ","Session ended · ")+launchedVersion);
#endif
        const auto key=runningId.toStdString()+"/"+std::to_string(runningLoader);
        statistics[key]=statistics.value(key,0LL)+elapsed;
        core::json entries=core::json::array({{{"id",runningId.toStdString()},{"name",launchedVersion.toStdString()},{"loader",runningLoader}}});
        for (const auto& entry:recent)
            if (entry.is_object() && entry.value("id","")+"/"+std::to_string(entry.value("loader",0))!=key && entries.size()<3)
                entries.push_back(entry);
        recent=entries;
        refreshRecents();
        if (profileNav->isChecked()) QTimer::singleShot(0,this,[this]{refreshStatistics();});
        lastPlayedEpoch = QDateTime::currentSecsSinceEpoch();
        lastPlayedVersion = launchedVersion;
        lastSessions[key]=lastPlayedEpoch;
        saveConfig();
    }
    wasRunning = running;
#ifdef CYBER_INTEL_UI
    if (profileNav->isChecked() && running) refreshDays();
#endif
#ifndef CYBER_INTEL_UI
    const qint64 totalSecs = playSeconds + (running ? sessionTimer.elapsed() / 1000 : 0);
    ui->chipPlaytime->setText(T(ChipPlaytime).arg(formatDuration(totalSecs)));
    if (running) {
        ui->chipLast->setText(T(ChipLastNow));
    } else if (lastPlayedEpoch == 0) {
        ui->chipLast->setText(T(ChipLastNever));
    } else {
        ui->chipLast->setText(
            T(ChipLast).arg(QDateTime::fromSecsSinceEpoch(lastPlayedEpoch).toString("dd.MM.yyyy HH:mm") +
                            (lastPlayedVersion.isEmpty() ? QString() : " (" + lastPlayedVersion + ")")));
    }

#else
    const int interval=!core::testRoot.empty() || locked() || !desktop->jobs.empty()?100:
        isMinimized() || !isVisible()?750:200;
    if (timer.interval()!=interval) timer.setInterval(interval);
#endif
    // Заголовок і «чіпи» показують обрану версію чи збірку
    QString title = "Minecraft";
    QString chipVer = "-";
    if (isPack) {
        title = ui->versionBox->currentData(Qt::UserRole+2).toString();
        chipVer = "Minecraft " + ui->versionBox->currentData(Qt::UserRole+3).toString();
    } else if (!verId.isEmpty()) {
        title = "Minecraft " + verId + (loader==core::Loader::Vanilla ? QString() : " · "+ui->loaderBox->currentText().section(" ",0,0));
        chipVer = verId;
    }
    ui->heroTitle->setToolTip(title);
    ui->heroTitle->setText(ui->heroTitle->fontMetrics().elidedText(title, Qt::ElideRight,
                           std::max(120,ui->heroTitle->width()-2)));
    ui->chipVersion->setText(T(ChipVersion).arg(chipVer));

    // Змінилась версія чи завантажувач: оновлюємо сторінку модів
    const QString context = verId + "|" + QString::number(int(loader))+"|"+QString::fromStdString(contentType());
    const QString packLoader=QString::fromLatin1(core::loaderSlug(modpackLoader()));
    if (previousLoader!=packLoader) {
#ifdef CYBER_INTEL_UI
        desktop->packBrowser.offset=desktop->packBrowser.total=0;
#endif
        sh.packs.ready=false;
        previousLoader=packLoader;
        packsRequested=false; packHasMore=false;
        ui->packResults->clear();
    }
    if (context != modsContext) {
#ifdef CYBER_INTEL_UI
        desktop->modBrowser.offset=desktop->modBrowser.total=0;
#endif
        sh.mods.ready=false;
        modsContext = context;
        ui->modResults->clear();
        modsRequested = false;
        modHasMore = false;
        sh.installedDirty = true;
        updateModsHint();
    }
    ensureCatalogs();
    if (sh.installedDirty.exchange(false)) { refreshInstalledList(); previousContext.clear(); }

    const bool modsChanged = fillCatalog(sh.mods, ui->modResults, modHasMore);
    const bool packsChanged = fillCatalog(sh.packs, ui->packResults, packHasMore);

    const bool packViewDirty = sh.pack.dirty.exchange(false);
    if (packViewDirty) rebuildPackMods();

    const bool iconsChanged = sh.iconsDirty.exchange(false);
    if (modsChanged || packsChanged || packViewDirty || iconsChanged) {
        applyIcons(ui->modResults);
        applyIcons(ui->packResults);
        applyIcons(ui->packModsList);
        updatePackPreview();
    }

    ui->progressBar->setValue(static_cast<int>(sh.st.progress.load() * 100.f));
    {
        std::lock_guard<std::mutex> lk(sh.st.m);
        ui->statusLabel->setText(QString::fromStdString(sh.st.text));
        while (shownLines < sh.st.lines.size())
            ui->logView->appendPlainText(QString::fromStdString(sh.st.lines[shownLines++]));

        if (shownLines>4000) {
            sh.st.lines.erase(sh.st.lines.begin(),sh.st.lines.begin()+3000);
            shownLines-=3000;
        }
        QStringList recent;
        const size_t from = sh.st.lines.size() > 5 ? sh.st.lines.size() - 5 : 0;
        for (size_t k = from; k < sh.st.lines.size(); ++k)
            recent << QString::fromStdString(sh.st.lines[k]);
        ui->logPreview->setText(recent.isEmpty() ? T(NoEvents) : recent.join("\n"));
    }
    {
        std::lock_guard<std::mutex> lk(sh.mods.st.m);
        ui->modStatusLabel->setText(QString::fromStdString(sh.mods.st.text));
    }
    {
        std::lock_guard<std::mutex> lk(sh.packs.st.m);
        ui->packStatusLabel->setText(QString::fromStdString(sh.packs.st.text));
    }
    ui->packProgress->setValue(static_cast<int>(sh.packs.st.progress.load() * 100.f));

    const bool modBusy = sh.mods.st.busy;
    const bool packBusy = sh.packs.st.busy;
    const bool ready = sh.state == 1;
    ui->modSearchButton->setEnabled(ready && !modBusy && !verId.isEmpty());
    ui->modMoreButton->setEnabled(ready && !modBusy && modHasMore);
    const bool canChangeMods = !locked();
    const bool modsAllowed = contentType()!="mod" || loader!=core::Loader::Vanilla;
    refreshHome();
#ifdef CYBER_INTEL_UI
    refreshIntelUi();
#endif
    if (!running && !sh.st.busy && sh.st.exitCode.exchange(0)!=0) diagnose();
    ui->modInstallButton->setEnabled(canChangeMods && modsAllowed && ui->modResults->currentItem() != nullptr);
    ui->modRemoveButton->setEnabled(canChangeMods && ui->installedList->currentItem() && !ui->installedList->currentItem()->isHidden());
    ui->modToggleButton->setEnabled(canChangeMods && ui->installedList->currentItem() && !ui->installedList->currentItem()->isHidden());
    ui->packSearchButton->setEnabled(ready && !packBusy);
    ui->packMoreButton->setEnabled(ready && !packBusy && packHasMore);
    ui->packRemoveButton->setEnabled(canChangeMods && ui->installedPacks->currentItem());
    ui->packInstallButton->setEnabled(canChangeMods && ui->packResults->currentItem() != nullptr);

    const bool canPlay = sh.state == 1 && ui->versionBox->currentIndex() >= 0 &&
                         canStartGame() && !ui->nickEdit->text().isEmpty();
    ui->playButton->setEnabled(canPlay);
    ui->playButton->setText(sh.st.gameRunning ? T(PlayRunning) : (sh.st.busy ? T(PlayLoading) : T(PlayBtn)));
}

// ---------- Фонова картинка ----------

void MainWindow::rebuildBackground() {
    if (bgSource.isNull()) return;
    const qreal dpr = devicePixelRatioF();
    const QSize target(qRound(width() * dpr), qRound(height() * dpr));
    if (target.isEmpty()) return;
    QPixmap scaled = bgSource.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const int x = (scaled.width() - target.width()) / 2;
    const int y = (scaled.height() - target.height()) / 2;
    bgScaled = scaled.copy(x, y, target.width(), target.height());
    bgScaled.setDevicePixelRatio(dpr);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
#ifdef CYBER_INTEL_UI
    if (desktop && desktop->fold && desktop->landscape) syncSidebar();
#else
    rebuildBackground();
#endif
}

void MainWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(5, 5, 5));
    if (!bgScaled.isNull()) p.drawPixmap(0, 0, bgScaled);
#ifdef CYBER_INTEL_UI
    const QColor colors[]={"#0c111c","#edf2f8","#000000","#10251e"};
    p.fillRect(rect(),colors[themeIndex]);
#else
    p.fillRect(rect(), QColor(0, 0, 0, 150));
#endif
}
