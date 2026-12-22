#pragma once
#include "extras.h"
#include "discover.h"
#include <QFileSystemWatcher>
#include <QScrollArea>
#include <QShortcut>
#include <QMenu>
#include <QSlider>
#include <QToolButton>
#include <QButtonGroup>
#include <QDateTime>
#include <QTabWidget>
#include <QProgressBar>
#include <deque>

struct MainWindow::IntelView : QObject {
    using QObject::QObject;
    desktopui::Landscape* landscape=nullptr;
    SkinView* model=nullptr;
    QToolButton *fold=nullptr,*coverEdit=nullptr;
    QList<QToolButton*> navigation;
    int sidebarWidth=0;
    QDialog* album;
    QPushButton *fix,*shots,*color,*wallpaper,*resetLook,*editArt,*updateMods,*exchange;
    QCheckBox* backupCheck;
    QTabWidget* settings;
    QComboBox* themes;
    QSlider *opacity,*soften;
    QLabel *shadeLabel,*blurLabel,*lookTitle,*schemeLabel,*lookHint;
    QLabel *ram, *edition, *timeHeading, *lastHeading, *avatar, *banner;
    QToolButton *add, *folder, *prefs, *options, *back;
    desktopui::LibraryCard *mods, *resources, *saves, *shaders;
    desktopui::Gallery* gallery;
    core::ModIndex modIndex;
    core::fs::path indexedDir;
    unsigned indexRevision=0;
    bool indexing=false;
    QFileSystemWatcher watcher;
    QTimer debounce;
    QScrollArea* rail;
    QVBoxLayout* tiles;
    QString root, active, lastQuickVersion, lastWorld;
    bool wasPlaying=false;
    int lastQuickLoader=0;
    unsigned revision=0;
    QPushButton *batch, *tasks, *modOnline, *modLocal, *packOnline, *packLocal;
    QPushButton *usePack, *importFiles, *modFolder, *worldFolder, *openWorld, *playWorld, *backupWorlds;
    QComboBox* enabledFilter;
    QListWidget* worlds;
    QLabel *worldTitle, *worldInfo, *localHint, *localStatus, *packHint, *ramValue;
    QLineEdit *modFilter, *worldFilter, *logFilter;
    desktopui::Discover modBrowser,packBrowser;
    unsigned avatarRevision=0;
    QString avatarKey;
    QHash<QString,QIcon> fileIcons;
    QPushButton *logNext, *logCopy, *archives, *manage, *switchLoader;
    QSlider* memory;
    QToolButton* navWorlds;
    QDialog* center=nullptr;
    QTabWidget* tools=nullptr;
    QPushButton *bell,*saved,*pauseQueue,*clearQueue,*stopTransfer,*updateAll,*scan,*clearNotices;
    QPushButton *folderImport,*packImport,*packExport,*checkTab,*sharing;
    QLabel *transferTitle,*rate,*updateText,*sharingHint,*statsLabel,*savedHint,*archiveNote;
    QListWidget *queue,*messages,*likes,*updates;
    QProgressBar* transferProgress;
    QList<QProgressBar*> bars;
    QList<QLabel*> dayLabels;
    int unread=0;
    struct Job {
        QString name,key;
        std::function<std::string(core::Status&)> work;
    };
    std::deque<Job> jobs;
    bool hold=false,wasBusy=false;
    std::shared_ptr<core::TransferMeter> meter;
    std::shared_ptr<core::Status> transferStatus;
    QElapsedTimer speedClock;
    quint64 lastBytes=0;
    double speed=0;
    QString lastJob,reviewKey;
    core::ModReview report;
};

namespace desktopui {
inline QLabel* caption(const QString& id,const QString& title={}) {
    auto* label=new QLabel(title);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName(id);
    return label;
}
inline QPushButton* actionButton(const char* name,Mark mark) {
    auto* b=new QPushButton;
    b->setObjectName(name);
    b->setIcon(QIcon(glyph(mark,16)));
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
inline void fitText(QLabel* label) {
    label->setMinimumWidth(0);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
}
inline void elideLabel(QLabel* label,const QString& text) {
    label->setToolTip(text);
    label->setText(label->fontMetrics().elidedText(text,Qt::ElideRight,qMax(20,label->width()-3)));
}
inline int hue(const QString& id) {
    unsigned seed=13;
    for (const auto c:id) seed=(seed*31+c.unicode())%360;
    return id.startsWith("pack:")?int(seed):-1;
}
}
