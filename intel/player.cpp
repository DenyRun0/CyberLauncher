#include "view.h"
#include "skinview.h"
#include "skincatalog.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QSaveFile>

using namespace desktopui;
using namespace extras;

void MainWindow::recordDays(qint64 end,qint64 seconds) {
    while (seconds>0) {
        auto date=QDateTime::fromSecsSinceEpoch(end-1).date();
        auto key=date.toString(Qt::ISODate).toStdString();
        auto duration=qMin(seconds,qMax<qint64>(1,end-date.startOfDay().toSecsSinceEpoch()));
        daily[key]=daily.value(key,0LL)+duration;
        end-=duration;seconds-=duration;
    }
    refreshDays();
}

void MainWindow::refreshDays() {
    const auto today=QDate::currentDate();
    auto* d=desktop;
    qint64 longest=1,total=0;
    QList<qint64> times;
    for (int i=0;i<7;++i) {
        auto day=today.addDays(i-6);
        auto seconds=qint64(daily.value(day.toString(Qt::ISODate).toStdString(),0LL));
        if (wasRunning) {
            const auto begin=QDateTime::currentSecsSinceEpoch()-sessionTimer.elapsed()/1000;
            seconds+=qMax<qint64>(0,qMin(day.addDays(1).startOfDay().toSecsSinceEpoch(),QDateTime::currentSecsSinceEpoch())-
                                    qMax(day.startOfDay().toSecsSinceEpoch(),begin));
        }
        times.append(seconds);longest=qMax(longest,seconds);total+=seconds;
    }
    int active=int(std::count_if(times.begin(),times.end(),[](qint64 n){return n>0;}));
    d->statsLabel->setText(local("За тиждень · %1 год %2 хв     /     Активних днів · %3     /     Сьогодні · %4 хв",
                                 "This week · %1 h %2 min     /     Active days · %3     /     Today · %4 min")
                           .arg(total/3600).arg(total/60%60).arg(active).arg(times.last()/60));
    for (int i=0;i<7;++i) {
        auto day=today.addDays(i-6);
        auto* bar=d->bars.at(i);
        bar->setRange(0,100);
        bar->setValue(int(times[i]*100/longest));
        auto label=QString("%1:%2").arg(times[i]/3600).arg(times[i]/60%60,2,10,QChar('0'));
        bar->setToolTip(day.toString("dd.MM.yyyy")+"  ·  "+label);
        d->dayLabels[i]->setText(day.toString("dd.MM")+"   "+label);
    }
}

// Three original visor-and-jacket textures so the interactive preview also
// works on a fresh offline install. Custom PNGs live in a separate folder.
static QFileInfoList builtInSkins() {
    QFileInfoList result;
    const QString cache=qs(core::u8(core::rootDir()/"cache"/"skin-gallery"));
    if (!QDir().mkpath(cache)) return result;
    auto create=[&](QString name,QColor color,QColor dark,QColor light){
        QString path=cache+"/"+name+".png";
        if (!QFileInfo::exists(path)) {
            QImage img(64,64,QImage::Format_ARGB32);
            img.fill(Qt::transparent);
            QPainter p(&img);
            const QColor graphite("#172435"),shade("#29384a"),sole("#101829");
            p.fillRect(0,0,32,16,dark);
            p.fillRect(0,8,32,5,color);
            p.fillRect(4,9,16,5,graphite);
            p.fillRect(8,10,8,3,sole);
            p.fillRect(9,11,6,1,light);p.fillRect(9,10,2,1,Qt::white);
            p.fillRect(10,14,4,1,shade);p.fillRect(11,15,2,1,sole);
            for (int x:{1,17}) {
                p.fillRect(x,10,3,4,dark);p.fillRect(x+1,11,1,2,light);
            }
            p.fillRect(16,16,24,16,dark);
            p.fillRect(16,20,24,8,color);
            p.fillRect(23,20,2,10,graphite);p.fillRect(20,27,8,2,dark);
            p.fillRect(21,21,2,2,light);p.fillRect(16,30,24,2,sole);
            p.fillRect(23,30,2,1,light);
            for (const auto& pos:{QPoint(40,16),QPoint(32,48)}) {
                p.save();p.translate(pos);
                p.fillRect(0,0,16,16,graphite);p.fillRect(0,0,16,8,color);
                p.fillRect(0,8,16,1,light);p.fillRect(0,9,16,3,dark);
                p.fillRect(0,13,16,1,shade);p.restore();
            }
            for (const auto& pos:{QPoint(0,16),QPoint(16,48)}) {
                p.save();p.translate(pos);
                p.fillRect(0,0,16,16,graphite);p.fillRect(0,6,16,3,shade);
                p.fillRect(4,7,4,2,dark);p.fillRect(0,11,16,1,color);
                p.fillRect(0,12,16,4,sole);p.fillRect(5,14,2,1,light);p.restore();
            }
            p.end();
            QSaveFile file(path);
            if (!file.open(QFile::WriteOnly) || !img.save(&file,"PNG") || !file.commit()) return;
        }
        result.append(QFileInfo(path));
    };
    create("Aurora",QColor("#1bb797"),QColor("#14665f"),QColor("#acffe2"));
    create("Orbit",QColor("#7860de"),QColor("#423675"),QColor("#ffbbf2"));
    create("Ember",QColor("#f16a43"),QColor("#953734"),QColor("#ffe596"));
    return result;
}

void MainWindow::updateModel() {
    if (!skinPath.isEmpty() && desktop->model->load(skinPath)) return;
    const auto files=builtInSkins();
    desktop->model->load(files.empty()?QString():files.first().absoluteFilePath());
}

void MainWindow::skinGallery() {
    auto* dialog=new QDialog(this);
    dialog->setWindowTitle(local("Галерея скінів","Skin gallery"));
    dialog->setObjectName("skinGallery");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(730,525);
    auto* layout=new QVBoxLayout(dialog);
    auto* content=new QHBoxLayout;
    layout->addLayout(content,1);
    auto* list=new QListWidget;
    list->setIconSize({54,54});
    list->setObjectName("skins");
    content->addWidget(list,1);
    auto* preview=new SkinView(dialog);
    preview->setObjectName("skinPreview");
    content->addWidget(preview,1);
    auto* text=caption("detail",local("PNG 64 × 64. Потягни модель для обертання. Вибір змінює лише вигляд у лаунчері.",
        "PNG 64 × 64. Drag to rotate. Selection affects the launcher preview only."));
    text->setWordWrap(true);
    layout->addWidget(text);
    auto* actions=new QHBoxLayout;
    layout->addLayout(actions);
    auto* add=actionButton("addSkin",Add);
    add->setText(local("Додати PNG","Add PNG"));
    auto* select=actionButton("primaryAction",User);
    select->setText(local("Вибрати","Select"));
    auto* close=new QPushButton(local("Закрити","Close"));
    auto* catalog=new QPushButton(local("Каталог скінів","Skin catalog"));
    actions->addWidget(catalog);
    actions->addWidget(add);actions->addStretch();actions->addWidget(close);actions->addWidget(select);
    connect(close,&QPushButton::clicked,dialog,&QDialog::reject);
    connect(list,&QListWidget::currentItemChanged,dialog,[preview,select](QListWidgetItem* item){
        select->setEnabled(item && preview->load(item->data(Qt::UserRole).toString()));
    });
    const auto folder=qs(core::u8(core::rootDir()/"skins"));
    auto refresh=[=](const QString& chosen){
        list->clear();
        select->setEnabled(false);
        auto files=builtInSkins();
        files.append(QDir(folder).entryInfoList({"*.png"},QDir::Files|QDir::NoSymLinks,QDir::Name));
        if (!skinPath.isEmpty() && !files.contains(QFileInfo(skinPath))) files.append(QFileInfo(skinPath));
        for (const auto& f:files) {
            QImageReader reader(f.absoluteFilePath(),"png");
            if (reader.size()!=QSize(64,64)) continue;
            auto img=reader.read();
            if (img.isNull()) continue;
            auto face=img.copy(8,8,8,8);
            QPainter painter(&face);
            painter.drawImage(0,0,img.copy(40,8,8,8));painter.end();
            auto* item=new QListWidgetItem(QIcon(QPixmap::fromImage(face.scaled(96,96))),f.completeBaseName().section("--",0,0),list);
            item->setData(Qt::UserRole,f.absoluteFilePath());
            item->setSizeHint({0,68});
            if (f.absoluteFilePath()==chosen) list->setCurrentItem(item);
        }
        if (list->count() && !list->currentItem()) list->setCurrentRow(0);
    };
    refresh(skinPath);
    connect(catalog,&QPushButton::clicked,dialog,[=]{
        openSkinCatalog(dialog,[=](const QString& path){
            refresh(path);
            if (list->currentItem() && list->currentItem()->data(Qt::UserRole).toString()==path)
                select->click();
        });
    });
    connect(add,&QPushButton::clicked,dialog,[=]{
        auto files=QFileDialog::getOpenFileNames(dialog,"PNG 64 × 64",{},"PNG (*.png)");
        if (files.isEmpty()) return;
        if (!QDir().mkpath(folder)) {error(dialog,folder);return;}
        QString last;
        int invalid=0;
        for (const auto& file:files) {
            QImageReader reader(file,"png");
            if (reader.size()!=QSize(64,64)) {++invalid;continue;}
            auto img=reader.read().convertToFormat(QImage::Format_RGBA8888);
            if (img.isNull()) {++invalid;continue;}
            auto hash=QCryptographicHash::hash(QByteArray(reinterpret_cast<const char*>(img.constBits()),img.sizeInBytes()),
                                               QCryptographicHash::Sha256).toHex().left(12);
            QString path=folder+"/"+QFileInfo(file).completeBaseName().left(50)+"--"+QString::fromLatin1(hash)+".png";
            QSaveFile dest(path);
            if (!dest.open(QFile::WriteOnly) || !img.save(&dest,"PNG") || !dest.commit()) {++invalid;continue;}
            last=path;
        }
        refresh(last);
        if (invalid) error(dialog,local("Не додано файлів · %1. Потрібен PNG 64 × 64.",
                                        "Skipped %1 files. Choose 64 × 64 PNG files.").arg(invalid));
    });
    connect(select,&QPushButton::clicked,dialog,[=]{
        if (!list->currentItem()) return;
        auto path=list->currentItem()->data(Qt::UserRole).toString();
        if (!skin->load(path)) return;
        skinPath=path;updateModel();saveConfig();
        skin->show();desktop->avatar->hide();
        postNotice(local("Скін профілю змінено","Profile preview updated"));
        dialog->accept();
    });
    dialog->open();
}

static QStringList droppedMods(const QMimeData* data) {
    QStringList files;
    for (const auto& url:data->urls()) {
        if (!url.isLocalFile()) return {};
        QFileInfo file(url.toLocalFile());
        if (file.suffix()!="jar" || file.isSymLink() || !file.isFile()) return {};
        files.append(file.absoluteFilePath());
    }
    return files;
}
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!locked() && !droppedMods(event->mimeData()).empty() && event->possibleActions().testFlag(Qt::CopyAction)) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}
void MainWindow::dropEvent(QDropEvent* event) {
    auto files=droppedMods(event->mimeData());
    if (files.empty() || locked()) return;
    event->setDropAction(Qt::CopyAction); event->accept();
    if (currentLoader()==core::Loader::Vanilla) {
        if (currentVersionId().startsWith("pack:")) {
            error(this,local("Спочатку вибери збірку з модами.","Select a modded instance first."));return;
        }
        if (QMessageBox::question(this,"Fabric",local("Увімкнути Fabric для імпорту модів?",
                    "Switch to Fabric to import mods?"))!=QMessageBox::Yes) return;
        ui->loaderBox->setCurrentIndex(1);
    }
    openLibrary(0,false);
    QTimer::singleShot(0,this,[this,files]{fileImport(files);});
}
