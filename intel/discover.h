#pragma once
#include "extras.h"
#include "widgets.h"
#include <QDateTime>
#include <QScrollArea>

namespace desktopui {
struct Discover {
    QWidget *pane=nullptr;
    QFrame *filters=nullptr;
    QList<QPushButton*> tabs;
    QList<QCheckBox*> categories;
    QComboBox *version=nullptr, *loader=nullptr, *environment=nullptr, *limit=nullptr;
    QLabel *versionTitle=nullptr, *loaderTitle=nullptr, *environmentTitle=nullptr, *categoryTitle=nullptr;
    QLabel *summary=nullptr, *sortTitle=nullptr, *pageLabel=nullptr, *empty=nullptr;
    QPushButton *reset=nullptr, *previous=nullptr, *next=nullptr;
    int offset=0, total=0;
    QString type;
    bool pending=false;
    void apply(core::SearchParams& params) const;
    void setType(const QString& name);
    void translate(bool packs);
};

class ProjectCard final : public QPushButton {
public:
    ProjectCard(const core::ModHit& project, QWidget* parent);
    void setArtwork(const QIcon& icon);
    QPushButton *install,*favorite;
protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
private:
    QPixmap image;
    QString name,author,description,downloads,follows,updated;
    QStringList tags;
};
QImage readProjectIcon(const QString& path,int edge=256);
QIcon projectAvatar(const QString& title);
QString tagName(QString key);
} // namespace desktopui
