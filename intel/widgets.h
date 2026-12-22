#pragma once
#include "art.h"
#include <QEvent>
#include <QStyle>
#include <QComboBox>
#include <QLabel>
#include "extras.h"
#include <QImageReader>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QScreen>

namespace desktopui {
using namespace artwork;
using extras::local;

inline QFont fontPx(int pixels, QFont::Weight weight=QFont::Normal) {
    QFont f=QApplication::font();
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

class Chevron final : public QLabel {
public:
    explicit Chevron(QComboBox* box):QLabel(box) {
        setPixmap(glyph(Down,14,QColor("#a6b9ce")));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedSize(14,14);
        box->installEventFilter(this);
    }
protected:
    bool eventFilter(QObject* object,QEvent* event) override {
        if (event->type()==QEvent::Resize || event->type()==QEvent::Show)
            move(parentWidget()->width()-25,(parentWidget()->height()-14)/2);
        return QLabel::eventFilter(object,event);
    }
};

// The cover is painted once per expose, without an animation loop.
class Landscape final : public QWidget {
    QImage original,soft;
    int darkness=76;
public:
    void setImage(QImage source,int level,int blur) {
        original=std::move(source);
        setFilter(level,blur);
    }
    void setFilter(int level,int blur) {
        darkness=level;
        soft=blur?original.scaledToWidth(qMin(original.width(),qMax(40,1000/(1+blur))),
                                        Qt::SmoothTransformation):original;
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        if (soft.isNull()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),18,18);
        p.setClipPath(shape);
        p.setRenderHint(QPainter::SmoothPixmapTransform,soft.width()!=704);
        QSize target=soft.size().scaled(size(),Qt::KeepAspectRatioByExpanding);
        p.drawImage(QRect((width()-target.width())/2,(height()-target.height())/2,
                          target.width(),target.height()),soft);
        QLinearGradient shade(0,0,width(),0);
        shade.setColorAt(0,QColor(4,11,23,qMax(158,darkness*255/100)));
        shade.setColorAt(.35,QColor(4,11,23,qMax(140,darkness*222/100)));
        shade.setColorAt(.72,QColor(4,11,23,darkness/4));
        shade.setColorAt(1,QColor(4,11,23,darkness));
        p.fillRect(rect(),shade);
        QLinearGradient base(0,height()*.60,0,height());
        base.setColorAt(0,QColor(5,10,20,0));
        base.setColorAt(1,QColor(5,10,20,150));
        p.fillRect(rect(),base);
        p.setClipping(false);
        p.setPen(QColor(178,209,250,50));
        p.drawPath(shape);
    }
};

class LibraryCard final : public QPushButton {
    QPixmap symbol, arrow, watermark;
    QColor tint;
    QString description,link;
    QStringList entries;
public:
    LibraryCard(Mark mark, QColor color):symbol(glyph(mark,23,color)),arrow(glyph(Arrow,16,color)),watermark(glyph(mark,132,color)),tint(color) {
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setMinimumSize(154,96);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
    }
    void labels(const QString& title,const QString& action) {
        setText(title);
        link=action;
        setAccessibleName(title);
        update();
    }
    void describe(const QString& value,const QStringList& names={}) {
        if (description==value && entries==names) return;
        entries=names;
        setToolTip(names.join("\n"));
        description=value;
        setAccessibleDescription(value);
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r=QRectF(rect()).adjusted(1,1,-1,-1);
        const bool hot=underMouse()||hasFocus();
        QLinearGradient wash(r.topLeft(),r.bottomRight());
        const int scheme=window()->property("scheme").toInt();
        const bool light=scheme==1;
        wash.setColorAt(0,QColor(light?"#ffffff":scheme==2?"#050505":scheme==3?"#1c3626":"#151f30"));
        wash.setColorAt(1,QColor(light?"#f7faff":scheme==2?"#000000":scheme==3?"#14271b":"#101926"));
        p.setBrush(wash);
        p.setPen(QPen(hot?tint:QColor(162,192,233,54),hot?1.6:1));
        p.drawRoundedRect(r,11,11);
        QRadialGradient glow(width(),0,width()*.80);
        QColor c=tint;
        c.setAlpha(hot?60:29);
        glow.setColorAt(0,c);c.setAlpha(0);glow.setColorAt(1,c);
        p.setBrush(glow);p.setPen(Qt::NoPen);p.drawRoundedRect(r,11,11);
        const int inset=width()<238?14:20;
        const int y=height()<125?(height()-68)/2:14;
        if(isDown()) p.translate(0,1);
        // Fine outlined watermark in the far corner, leaving the count readable.
        p.save();
        p.setOpacity(hot?.13:.075);
        const int side=qMin(width()/3,height()*2/3);
        p.drawPixmap(QRect(width()-side-inset,y,side,side),watermark);
        p.restore();
        c.setAlpha(32);
        p.setBrush(c);p.drawRoundedRect(QRectF(inset,y,37,37),10,10);
        p.drawPixmap(inset+7,y+7,symbol);
        auto label=[&](int x,int top,int space,QString value,QFont f,QColor color) {
            p.setFont(f);p.setPen(color);
            p.drawText(QRect(x,top,space,24),Qt::AlignVCenter|Qt::AlignLeft,
                       p.fontMetrics().elidedText(value,Qt::ElideRight,space));
        };
        label(inset+48,y+6,width()-2*inset-48,text(),fontPx(width()<205?14:17,QFont::DemiBold),light?QColor("#12213a"):QColor(Qt::white));
        label(inset,y+43,width()-inset*2,description,fontPx(14),QColor(light?"#455978":"#b5c2d6"));
        if (!entries.isEmpty() && height()>=165) {
            int top=y+75, left=inset;
            p.setFont(fontPx(12,QFont::DemiBold));
            for (const auto& name:entries) {
                if (left+28>width()-inset) break;
                const auto color=QColor::fromHsv(int(qHash(name,0)%360),112,226);
                p.setPen(Qt::NoPen);
                p.setBrush(color);
                p.drawEllipse(QRectF(left,top,26,26));
                p.setPen(QColor("#0c1625"));
                p.drawText(QRect(left,top,26,26),Qt::AlignCenter,name.left(1).toUpper());
                left+=30;
            }
        }
        if (height()<125) return;
        label(inset,height()-y-24,width()-2*inset-19,link,fontPx(13,QFont::DemiBold),tint);
        p.drawPixmap(width()-inset-16+(hot?3:0),height()-y-20,arrow);
    }
};

inline void fullScreenPhoto(QWidget* owner,const QImage& image) {
    if (image.isNull()) return;
    auto* dialog=new QDialog(owner);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setStyleSheet("QDialog {background:black;}");
    auto* layout=new QVBoxLayout(dialog);
    auto* label=new QLabel;
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    label->setAlignment(Qt::AlignCenter);
    label->setPixmap(QPixmap::fromImage(image).scaled(owner->screen()->size()-QSize(24,85),
                     Qt::KeepAspectRatio,Qt::SmoothTransformation));
    layout->addWidget(label,1);
    auto* exit=new QPushButton(local("Закрити  ·  Esc","Close  ·  Esc"));
    layout->addWidget(exit,0,Qt::AlignCenter);
    QObject::connect(exit,&QPushButton::clicked,dialog,&QDialog::reject);
    dialog->showFullScreen();
}

class Gallery final : public QFrame {
    QImage fallback=dusk(), preview;
    QStringList shots;
    int index=0;
    unsigned generation=0;
    QLabel *heading, *note;
    QToolButton *prev, *next;
    void showShot(int offset) {
        const auto ticket=++generation;
        expand->setEnabled(false);
        if(shots.isEmpty()) {
            preview={};
            note->setText(local("Зроби перший знімок у грі","Take your first shot in game"));
            update();
            return;
        }
        index=(index+offset+shots.size())%shots.size();
        const QString file=shots.at(index);
        note->setText(QString("%1 / %2").arg(index+1).arg(shots.size()));
        extras::background(this,[file]{
            QImageReader source(file);
            const QSize size=source.size();
            if(size.isEmpty() || qint64(size.width())*size.height()>48000000) return QImage{};
            source.setScaledSize(size.scaled(1600,1200,Qt::KeepAspectRatio).boundedTo(size));
            return source.read();
        },[this,ticket](QImage image){
            if(ticket!=generation) return;
            preview=image;expand->setEnabled(!image.isNull());
            if(preview.isNull()) note->setText(local("Не вдалося відкрити знімок","Cannot load screenshot"));
            update();
        },[](const QString&){});
    }
public:
    QPushButton* folder;
    QToolButton* expand;
    Gallery() {
        setMinimumWidth(210);
        auto* box=new QVBoxLayout(this);
        box->setContentsMargins(19,17,19,19);box->setSpacing(7);
        auto* row=new QHBoxLayout;
        auto nav=[&](Mark mark,int offset) {
            auto* button=new QToolButton;
            button->setIcon(QIcon(glyph(mark,18)));button->setFixedSize(32,32);
            button->setStyleSheet("QToolButton{background:rgba(6,12,25,166);border-radius:9px;} QToolButton:hover{background:#435977;}");
            if (offset) connect(button,&QToolButton::clicked,this,[this,offset]{showShot(offset);});
            row->addWidget(button);button->hide();
            return button;
        };
        expand=nav(Camera,0);
        connect(expand,&QToolButton::clicked,this,[this]{
            fullScreenPhoto(this,preview);
        });
        row->addStretch();prev=nav(Back,-1);next=nav(Arrow,1);
        box->addLayout(row);box->addStretch();
        heading=new QLabel;
        heading->setStyleSheet("font-size:21px;font-weight:700;color:white;");
        note=new QLabel;
        note->setStyleSheet("font-size:13px;color:#dce3f3;");
        note->setWordWrap(true);
        folder=new QPushButton;
        folder->setIcon(QIcon(glyph(Folder,16)));
        folder->setStyleSheet("QPushButton{background:rgba(149,166,200,40);border:1px solid rgba(210,220,245,55);} QPushButton:hover{background:#40516b;}");
        box->addWidget(heading);box->addWidget(note);box->addSpacing(3);box->addWidget(folder,0,Qt::AlignLeft);
    }
    void translate() {
        heading->setText(local("Скриншоти","Screenshots"));
        folder->setText(local("Відкрити папку","Open folder"));
        expand->setToolTip(local("Відкрити знімок","Open screenshot"));
        prev->setToolTip(local("Попередній знімок","Previous screenshot"));
        next->setToolTip(local("Наступний знімок","Next screenshot"));
        if(shots.isEmpty()) showShot(0);
    }
    void setShots(const QStringList& files) {
        if(files==shots) return;
        shots=files;index=0;preview={};
        expand->setVisible(!files.empty());
        prev->setVisible(files.size()>1);
        next->setVisible(files.size()>1);
        showShot(0);
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const QImage& img=preview.isNull()?fallback:preview;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),15,15);
        p.setClipPath(clip);
        auto size=img.size().scaled(this->size(),Qt::KeepAspectRatioByExpanding);
        p.setRenderHint(QPainter::SmoothPixmapTransform,!preview.isNull());
        p.drawImage(QRect((width()-size.width())/2,(height()-size.height())/2,size.width(),size.height()),img);
        QLinearGradient shade(0,height()-172,0,height());
        shade.setColorAt(0,QColor(9,14,26,0));
        shade.setColorAt(.52,QColor(9,14,26,212));
        shade.setColorAt(1,QColor(9,14,26,251));
        p.fillRect(rect(),shade);
        p.setClipping(false);p.setPen(QColor(193,207,242,58));p.drawPath(clip);
    }
};

} // namespace desktopui
