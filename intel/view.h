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

struct MainWindow::IntelView : QObject {
    using QObject::QObject;
    QLabel *ram, *edition, *timeHeading, *lastHeading, *avatar, *banner;
    QToolButton *add, *folder, *prefs, *options, *back;
    desktopui::LibraryCard *mods, *resources, *saves, *shaders;
    desktopui::Gallery* gallery;
    QFileSystemWatcher watcher;
    QTimer debounce;
    QScrollArea* rail;
    QVBoxLayout* tiles;
    QString root, active, lastQuickVersion;
    bool wasPlaying=false;
    int lastQuickLoader=0;
    unsigned revision=0;
    QPushButton *create, *tasks, *modOnline, *modLocal, *packOnline, *packLocal;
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
