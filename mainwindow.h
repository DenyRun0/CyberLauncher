#pragma once
// core.hpp підключаємо ПЕРШИМ, до заголовків Qt
#include "core.hpp"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPixmap>
#include <QString>
#include <QTimer>

#include <atomic>
#include <map>
#include <functional>
#include <QStringList>
#include <mutex>
#include <thread>
#include <vector>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE
class QComboBox;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QToolButton;
class QCheckBox;
class QLabel;
class QPushButton;
class SkinView;
class Presence;
class QProgressDialog;

// Результати пошуку в каталозі Modrinth (моди або збірки)
struct Catalog {
    std::mutex m;
    std::vector<core::ModHit> hits;
    bool append = false;
    int total=0;
    std::atomic<bool> querying{false};
    std::atomic<bool> ready{false};
    core::Status st;
};

// Склад вибраної ВСТАНОВЛЕНОЇ збірки: jar-файли з папки mods і знайдені для них проєкти Modrinth
// (щоб показати іконку кожного мода). Заповнюється у фоні.
struct PackView {
    struct Cached {
        std::vector<std::string> files;
        std::vector<int> hitIndex;
        std::vector<core::ModHit> hits;
        std::string coverId;
    };
    std::mutex m;
    std::string slug;                // для якої збірки зібрано дані
    std::vector<std::string> files;  // назви jar-файлів
    std::vector<int> hitIndex;       // індекс у hits або -1, якщо проєкт не знайдено
    std::vector<core::ModHit> hits;
    std::string coverId;             // projectId збірки на Modrinth (для обкладинки), може бути порожнім
    std::map<std::string, Cached> cache;
    std::atomic<bool> dirty{false};
    std::atomic<int> generation{0};  // збільшується при виборі іншої збірки; старі потоки самі завершуються
};

// Спільний стан для фонових потоків. Навмисно не видаляється:
// потоки можуть жити до виходу з програми.
struct Shared {
    std::vector<core::VersionInfo> versions;
    std::mutex m;
    std::atomic<int> state{0};  // 0 - завантажується, 1 - готово, 2 - помилка
    core::Status st;            // стан гри

    Catalog mods, packs;
    PackView pack;

    std::mutex im;  // іконки каталогів: id проєкту -> файл
    std::map<std::string, std::string> icons;
    std::atomic<bool> iconsDirty{false};

    std::atomic<bool> installedDirty{true};
    std::atomic<bool> profilesDirty{true};
    std::mutex pm;
    std::string newPack;  // щойно встановлена збірка
};

// Куди ставити моди: версія гри та папка
struct Target {
    std::string mc;
    std::string loaderVersion;
    std::filesystem::path dir;
    core::Loader loader = core::Loader::Fabric;
    bool isPack = false;
    std::string packName;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
#ifdef CYBER_INTEL_UI
    bool smokeActivity();
    bool smokeServer();
#endif

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    // Slot з назвою on_<ім'я елемента>_<сигнал> Qt підключає до кнопки САМ.
    void on_playButton_clicked();
    void on_refreshButton_clicked();
    void on_openFolderButton_clicked();
    void on_snapshotsCheck_toggled(bool checked);
    void on_languageBox_currentIndexChanged(int index);

    void on_modSearchButton_clicked();
    void on_modSearchEdit_returnPressed();
    void on_modCategoryBox_currentIndexChanged(int index);
    void on_modSortBox_currentIndexChanged(int index);
    void on_modMoreButton_clicked();
    void on_modInstallButton_clicked();
    void on_modRemoveButton_clicked();
    void on_modToggleButton_clicked();

    void on_packSearchButton_clicked();
    void on_packSearchEdit_returnPressed();
    void on_packSortBox_currentIndexChanged(int index);
    void on_packMoreButton_clicked();
    void on_packInstallButton_clicked();
    void on_packRemoveButton_clicked();

    void pollStatus();

private:
#ifdef CYBER_INTEL_UI
    struct IntelView;
    IntelView* desktop = nullptr;
    void setupIntelUi();
    void cyberFix();
    void comparePacks();
    void installSelection();
    void graphicsOptions();
    void showHistory();
    void syncSidebar(bool animate=false);
    void refreshCover();
    void setupAppearance();
    void translateAppearance();
    void editCover();
    void updateModel();
    QPixmap instanceIcon(const QString& id,int pixels) const;
    void setupCenter();
    void translateCenter();
    void openCenter(int tab);
    void refreshCenter();
    void refreshFavorites();
    void refreshModIndex();
    void archiveAddon(const core::fs::path& path,bool mod);
    void removeCatalogMod(const std::string& id);
    void updateModAction(QPushButton* button,const std::string& id,const QString& title,bool canInstall);
    void postNotice(const QString& message,bool failed=false);
    void setFavorite(const core::ModHit& hit,const std::string& kind,bool value);
    void openProject(const core::ModHit& hit,const std::string& kind);
    void queueProject(const core::ModHit& hit,const std::string& kind,const std::string& pin={});
    void enqueue(const QString& name,const QString& key,std::function<std::string(core::Status&)> worker);
    void scanUpdates();
    void runPreflight(const QString& world,const QString& server);
    void importInstance(bool folder);
    void exportInstance();
    void skinGallery();
    void recordDays(qint64 end,qint64 seconds);
    void refreshDays();
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void setupLibrary();
    void setupDiscover(bool packs);
    void refreshDiscover();
    void fillDiscoverVersions();
    void mountProject(QListWidget* list,QListWidgetItem* item,const core::ModHit& h);
    void loadLocalAvatars();
    void openLibrary(int type,bool online);
    void translateLibrary();
    void refreshLibrary();
    void rebuildRail();
    void editInstance(bool edit);
    void setupWorlds();
    void showWorlds();
    void filterLocal();
    void fileImport(QStringList files={});
    void activateInstance(const QString& id);
    void selectCatalog(bool packs, bool online);
    void setupPreferences();
    void translatePreferences();
    void translateIntelUi();
    void refreshIntelUi();
    void reloadInstance();
    void openInstanceFolder(const QString& subdir);
#endif
    void setupExtras();
    void translateExtras();
    void refreshHome();
    void configureProfile();
    void launchGame(const QString& world,const QString& server={},bool checked=false);
    int instanceRam() const;
    core::Loader modpackLoader() const;
    QComboBox* packFilter=nullptr;
    bool onlineMods=true, onlinePacks=true;
    void showServices();
    void showServers();
    void checkRelease(bool silent);
    void signIn();
    void backup();
    void reviewMods(bool automatic = false);
    void diagnose();
    void refreshRecents();
    void refreshStatistics();
    void setAccent(const QString&);
    void installProject(const std::string& id, const Target& t, const std::string& kind);
    std::string contentType() const;
    bool locked() const;
    bool canStartGame() const;
    void closeEvent(QCloseEvent* event) override;
    void loadVersionsAsync();
    void fillVersionBox(const QString& forceId = QString());
    void loadConfig();
    void saveConfig();
    void rebuildBackground();

    // Мова
    void retranslateUi();
    void fillCombos();
    void updateModsHint();

    void refreshInstalledList();
    void refreshInstalledPacks();
    void runModSearch(bool append);
    void runPackSearch(bool append);
    void startSearch(Catalog& c, const core::SearchParams& p, bool append);
    bool fillCatalog(Catalog& c, QListWidget* list, bool& hasMore);
    void applyIcons(QListWidget* list);
    void ensureCatalogs();

    // Прев'ю збірки та іконки її модів
    void updatePackPreview();
    void startPackResolve(const std::string& slug);
    void rebuildPackMods();

    QString currentVersionId() const;
    core::Loader currentLoader() const;
    bool currentTarget(Target& t) const;

    Ui::MainWindow* ui;
    Shared& sh;
    QTimer timer;
    bool transferring=false;
    bool extraBusy = false, checkUpdates = true, autoMods = false, autoInstall = false;
    core::Account account;
    std::shared_ptr<std::atomic<bool>> loginCancel;
    QString clientId, discordId, backgroundPath, skinPath, accent = "#22d65f", baseStyle;
    int themeIndex=0, shade=76, blur=0;
    bool expanded=false, autoBackup=false;
    core::json covers=core::json::object();
    QString previousContext, previousLoader;
    core::json recent = core::json::array(), servers = core::json::array(), statistics = core::json::object();
    core::json favorites=core::json::object(),daily=core::json::object(),notices=core::json::array();
    core::json lastSessions=core::json::object();
    QString runningId;
    int runningLoader = 0;
    Target runningTarget;
    QToolButton* profileNav = nullptr;
    QLabel *profileHeading = nullptr, *profileSummary = nullptr;
    QListWidget* profileList = nullptr;
    SkinView* skin = nullptr;
    Presence* presence = nullptr;
    QComboBox* typeBox = nullptr;
    QLabel *homeInfo = nullptr, *recentTitle = nullptr;
    QPushButton *pauseBtn = nullptr, *cancelBtn = nullptr, *modReview = nullptr, *newProfile = nullptr,
                *loginBtn = nullptr, *backupBtn = nullptr, *settingsBtn = nullptr, *serverBtn = nullptr,
                *logsBtn = nullptr, *updateBtn = nullptr, *newsBtn = nullptr, *skinBtn = nullptr;
    std::vector<QPushButton*> recentButtons;
    std::thread worker;
    QString wantedVersion;
    QPixmap bgSource;  // фонова картинка
    QPixmap bgScaled;  // вона ж, підігнана під розмір вікна
    size_t shownLines = 0;
    bool versionsShown = false;

    // Час у грі
    QElapsedTimer sessionTimer;
    bool wasRunning = false;
    qint64 playSeconds = 0;
    qint64 lastPlayedEpoch = 0;
    QString lastPlayedVersion;
    QString launchedVersion;

    // Каталоги
    QString modsContext;  // "версія|завантажувач", щоб помітити зміну
    bool modsRequested = false;
    bool packsRequested = false;
    bool modHasMore = false;
    bool packHasMore = false;
    bool previewInstalled = false;  // прев'ю показує встановлену збірку (true) чи збірку з каталогу
};
