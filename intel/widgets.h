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

class LibraryCard final : public QPushButton {
    QPixmap symbol, arrow, watermark;
    QColor tint;
    QString description,link;
    QStringList entries;
public:
    LibraryCard(Mark mark, QColor color):symbol(glyph(mark,23,color)),arrow(glyph(Arrow,16,color)),watermark(glyph(mark,132,color)),tint(color) {
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setMinimumSize(176,124);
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
        wash.setColorAt(0,QColor(15,23,39,222));
        wash.setColorAt(1,QColor(11,17,29,232));
        p.setBrush(wash);
        p.setPen(QPen(hot?tint:QColor(162,192,233,54),hot?1.6:1));
        p.drawRoundedRect(r,11,11);
        QRadialGradient glow(width(),0,width()*.80);
        QColor c=tint;
        c.setAlpha(hot?60:29);
        glow.setColorAt(0,c);c.setAlpha(0);glow.setColorAt(1,c);
        p.setBrush(glow);p.setPen(Qt::NoPen);p.drawRoundedRect(r,11,11);
        const int inset=width()<238?14:20;
        const int y=height()<152?14:21;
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
        label(inset+48,y+6,width()-2*inset-48,text(),fontPx(width()<246?16:19,QFont::DemiBold),Qt::white);
        label(inset,y+43,width()-inset*2,description,fontPx(14),QColor("#b5c2d6"));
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
        label(inset,height()-y-24,width()-2*inset-19,link,fontPx(13,QFont::DemiBold),tint);
        p.drawPixmap(width()-inset-16+(hot?3:0),height()-y-20,arrow);
    }
};

class Gallery final : public QFrame {
    QImage fallback=dusk(), preview;
    QStringList shots;
    int index=0;
    unsigned generation=0;
    QLabel *heading, *note;
    QToolButton *prev, *next;
    void showShot(int offset) {
        const auto ticket=++generation;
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
            preview=image;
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
            if (!shots.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(shots.at(index)));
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

// Long Modrinth descriptions stay on one line, with downloads separated from the title.
class ProjectRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter,const QStyleOptionViewItem& opt,const QModelIndex& idx) const override {
        auto& p=*painter;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QRect b=opt.rect.adjusted(2,2,-2,-2);
        if(opt.state & (QStyle::State_Selected|QStyle::State_MouseOver)) {
            p.setBrush(QColor(opt.state & QStyle::State_Selected?"#1b4545":"#253045"));
            p.setPen(Qt::NoPen);p.drawRoundedRect(b,8,8);
        }
        const auto parts=idx.data().toString().split('\n');
        const auto icon=qvariant_cast<QIcon>(idx.data(Qt::DecorationRole));
        icon.paint(&p,QRect(b.x()+12,b.y()+12,56,56));
        for(int i=0;i<3;++i) {
            p.setFont(fontPx(i==0?16:i==1?13:12,i==0?QFont::DemiBold:QFont::Normal));
            p.setPen(QColor(i==0?"#f4f8ff":i==1?"#b4c3d8":"#64d9c3"));
            const int space=qMax(0,b.width()-98);
            const QString text=i==2?parts.last():parts.value(i);
            p.drawText(QRect(b.x()+82,b.y()+9+i*21,space,21),Qt::AlignLeft|Qt::AlignVCenter,
                       p.fontMetrics().elidedText(text,Qt::ElideRight,space));
        }
        p.restore();
    }
};
} // namespace desktopui
