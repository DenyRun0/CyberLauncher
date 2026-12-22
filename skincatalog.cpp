#include "extras.h"
#include "skincatalog.h"
#include "mineskin.h"
#include "skinview.h"
#include <QBuffer>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QScrollBar>
#include <QTimer>
#include <QSignalBlocker>

using extras::local;

namespace {
QImage texture(QByteArray bytes) {
    QBuffer buf(&bytes);
    buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf,"png");
    if (reader.size()!=QSize(64,64)) return {};
    auto img=reader.read();
    return img.size()==QSize(64,64) ? img : QImage{};
}

QIcon thumbnail(const QImage& img) {
    QImage out(24,32,QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    auto part=[&](int x,int y,int u,int v,int w,int h,int dx,int dy) {
        p.drawImage(x,y,img,u,v,w,h);
        p.drawImage(x,y,img,u+dx,v+dy,w,h);
    };
    part(8,0,8,8,8,8,32,0);
    part(8,8,20,20,8,12,0,16);
    part(4,8,44,20,4,12,0,16);
    part(16,8,36,52,4,12,16,0);
    part(8,20,4,20,4,12,0,16);
    part(12,20,20,52,4,12,-16,0);
    p.end();
    return QIcon(QPixmap::fromImage(out.scaled(72,96)));
}

class MineSkinDialog final : public QDialog {
    QNetworkAccessManager net;
    QLineEdit* search=new QLineEdit;
    QComboBox* order=new QComboBox;
    QListWidget* grid=new QListWidget;
    SkinView* model=new SkinView(this);
    QLabel* status=new QLabel;
    QPushButton* more=new QPushButton;
    QPushButton* save=new QPushButton;
    QTimer debounce;
    QString cursor;
    QSet<QString> seen;
    int generation=0, active=0;
    bool loading=false;

    QNetworkReply* request(const QUrl& url,int limit) {
        QNetworkRequest req(url);
        req.setRawHeader("User-Agent","CyberLauncher/3.2 (+https://github.com/DenyRun0/CyberLauncher)");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(15000);
        auto* reply=net.get(req);
        reply->setReadBufferSize(limit+1);
        connect(reply,&QIODevice::readyRead,reply,[reply,limit]{
            if (reply->bytesAvailable()>limit) reply->abort();
        });
        connect(reply,&QNetworkReply::finished,reply,&QObject::deleteLater);
        return reply;
    }

    void selection() {
        auto* item=grid->currentItem();
        auto img=item ? item->data(Qt::UserRole+1).value<QImage>() : QImage{};
        model->setTexture(img);
        save->setEnabled(!img.isNull());
    }

    void pump() {
        const auto viewport=grid->viewport()->rect();
        for (int i=0;i<grid->count() && active<5;++i) {
            auto* item=grid->item(i);
            if (item->data(Qt::UserRole+1).isValid() || !grid->visualItemRect(item).intersects(viewport)) continue;
            item->setData(Qt::UserRole+1,false);
            ++active;
            auto* reply=request(QUrl("https://textures.minecraft.net/texture/"+item->data(Qt::UserRole).toString()),262144);
            connect(reply,&QNetworkReply::finished,this,[this,reply,item,id=generation]{
                --active;
                if (id==generation) {
                    auto image=reply->error()==QNetworkReply::NoError ? texture(reply->readAll()) : QImage{};
                    item->setData(Qt::UserRole+1,QVariant::fromValue(image));
                    if (image.isNull()) item->setText(local("Повторити","Retry"));
                    else item->setIcon(thumbnail(image));
                    if (item==grid->currentItem()) selection();
                }
                pump();
            });
        }
    }

    void loadPage() {
        if (loading) return;
        auto filter=search->text().simplified();
        if (filter.contains(QRegularExpression("[^A-Za-z0-9 _-]"))) {
            status->setText(local("Введи назву латиницею","Use Latin letters, numbers, - or _"));
            return;
        }
        loading=true;
        more->setEnabled(false);
        status->setText(local("Завантаження…","Loading…"));
        auto* reply=request(mineskin::endpoint(order->currentIndex()==1,filter,cursor),524288);
        connect(reply,&QNetworkReply::finished,this,[this,reply,id=generation]{
            if (id!=generation) return;
            loading=false;
            auto page=reply->error()==QNetworkReply::NoError ? mineskin::parse(reply->readAll()) : mineskin::Page{};
            if (!page.valid) {
                status->setText(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==429 ?
                    local("Ліміт MineSkin. Спробуй пізніше.","MineSkin limit. Try again later.") :
                    local("Не вдалося отримати список","Could not load skins"));
                more->setText(local("Повторити","Retry"));
                more->setEnabled(true);
                return;
            }
            int old=grid->count();
            for (const auto& entry:page.entries) {
                if (seen.contains(entry.hash)) continue;
                seen.insert(entry.hash);
                auto* item=new QListWidgetItem(entry.name);
                item->setSizeHint({128,146});
                item->setData(Qt::UserRole+2,entry.name);
                item->setToolTip(entry.name.toHtmlEscaped());
                item->setData(Qt::UserRole,entry.hash);
                grid->addItem(item);
            }
            if (!grid->currentItem() && grid->count()) grid->setCurrentRow(0);
            status->setText(grid->count() ? local("Скінів · %1","Skins · %1").arg(grid->count()) :
                                          local("Нічого не знайдено","No results"));
            more->setText(local("Показати ще","Show more"));
            more->setEnabled(!page.next.isEmpty() && cursor!=page.next && !page.entries.isEmpty());
            cursor=page.next;
            grid->doItemsLayout();
            if (old && grid->count()>old) grid->scrollToItem(grid->item(old));
            pump();
        });
    }

    void reset() {
        loading=false;
        seen.clear();
        cursor.clear();
        ++generation;
        const QSignalBlocker block(grid->verticalScrollBar());
        grid->clear();
        selection();
        more->setEnabled(false);
        status->setText(local("Пошук…","Searching…"));
        debounce.start(400);
    }

public:
    explicit MineSkinDialog(QWidget* parent,std::function<void(QString)> saved):QDialog(parent) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(local("Каталог скінів · MineSkin","Skin catalog · MineSkin"));
        resize(890,610);
        auto* layout=new QVBoxLayout(this);
        auto* top=new QHBoxLayout;
        layout->addLayout(top);
        search->setPlaceholderText(local("Пошук латиницею · ninja, blue…","Search · ninja, blue…"));
        search->setMaxLength(32);
        search->setClearButtonEnabled(true);
        order->addItem(local("Нові","Latest"));
        order->addItem(local("Популярні","Popular"));
        top->addWidget(search,1);
        top->addWidget(order);
        auto* source=new QPushButton("MineSkin ↗");
        top->addWidget(source);
        connect(source,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl("https://mineskin.org/"));});
        auto* center=new QHBoxLayout;
        layout->addLayout(center,1);
        grid->setViewMode(QListView::IconMode);
        grid->setMovement(QListView::Static);
        grid->setResizeMode(QListView::Adjust);
        grid->setGridSize({132,150});
        grid->setIconSize({72,96});
        grid->setUniformItemSizes(false);
        grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        grid->setTextElideMode(Qt::ElideRight);
        center->addWidget(grid,3);
        center->addWidget(model,1);
        layout->addWidget(new QLabel(local("Потягни модель для обертання. Скін змінюється тільки в лаунчері.",
                                           "Drag to rotate. The skin changes only in the launcher.")));
        auto* bottom=new QHBoxLayout;
        layout->addLayout(bottom);
        bottom->addWidget(status,1);
        more->setText(local("Показати ще","Show more"));
        bottom->addWidget(more);
        auto* closeButton=new QPushButton(local("Закрити","Close"));
        bottom->addWidget(closeButton);
        save->setObjectName("primaryAction");
        save->setText(local("Зберегти й вибрати","Save and select"));
        save->setEnabled(false);
        bottom->addWidget(save);
        for (auto* button:findChildren<QPushButton*>()) button->setAutoDefault(false);
        debounce.setSingleShot(true);
        connect(&debounce,&QTimer::timeout,this,&MineSkinDialog::loadPage);
        connect(search,&QLineEdit::textChanged,this,&MineSkinDialog::reset);
        connect(order,&QComboBox::currentIndexChanged,this,&MineSkinDialog::reset);
        connect(more,&QPushButton::clicked,this,&MineSkinDialog::loadPage);
        connect(grid,&QListWidget::currentItemChanged,this,&MineSkinDialog::selection);
        connect(grid,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){
            if (item->data(Qt::UserRole+1).metaType().id()==QMetaType::QImage &&
                item->data(Qt::UserRole+1).value<QImage>().isNull()) {
                item->setText(item->data(Qt::UserRole+2).toString());
                item->setData(Qt::UserRole+1,QVariant());
                pump();
            }
        });
        connect(grid->verticalScrollBar(),&QScrollBar::valueChanged,this,&MineSkinDialog::pump);
        connect(grid->verticalScrollBar(),&QScrollBar::rangeChanged,this,[this]{QTimer::singleShot(0,this,&MineSkinDialog::pump);});
        connect(closeButton,&QPushButton::clicked,this,&QDialog::reject);
        connect(save,&QPushButton::clicked,this,[this,saved]{
            auto* item=grid->currentItem();
            if (!item) return;
            auto image=item->data(Qt::UserRole+1).value<QImage>();
            if (image.isNull()) return;
            auto folder=extras::qs(core::u8(core::rootDir()/"skins"));
            auto name=item->text().replace(QRegularExpression("[^a-zA-Z0-9 _-]"),"_").left(40);
            auto path=folder+"/MineSkin "+name+"--"+item->data(Qt::UserRole).toString()+".png";
            QSaveFile file(path);
            if (!QDir().mkpath(folder) || !file.open(QIODevice::WriteOnly) || !image.save(&file,"PNG") || !file.commit()) {
                extras::error(this,local("Не вдалося зберегти PNG","Could not save PNG"));
                return;
            }
            saved(path);
            accept();
        });
        loadPage();
    }
};
}

void openSkinCatalog(QWidget* parent,std::function<void(QString)> saved) {
    (new MineSkinDialog(parent,std::move(saved)))->open();
}
