#include "discover.h"
#include <QPainterPath>
#include <QResizeEvent>
#include <QTextLayout>
#include <QTextDocument>

namespace desktopui {
using extras::qs;
using extras::local;

static QString compactNumber(long long n) {
    if (n>=1000000) return QString::number(n/1e6,'f',1)+"M";
    if (n>=1000) return QString::number(n/1e3,'f',1)+"K";
    return QString::number(n);
}

QIcon projectAvatar(const QString& title) {
    QPixmap avatar(192,192);
    avatar.fill(Qt::transparent);
    QPainter p(&avatar);
    p.setRenderHint(QPainter::Antialiasing);
    unsigned hue=51;
    for (const auto c:title) hue=(hue*33u+c.unicode())%360u;
    QLinearGradient grad(0,0,192,192);
    grad.setColorAt(0,QColor::fromHsv(hue,155,209));
    grad.setColorAt(1,QColor::fromHsv((hue+36)%360,189,128));
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawRoundedRect(0,0,192,192,36,36);
    p.setBrush(QColor(255,255,255,23));
    p.drawRoundedRect(116,-20,102,99,20,20);
    p.drawRoundedRect(-21,135,102,90,20,20);
    QString text=title.section('.',0,0).simplified();
    const auto parts=text.split(' ',Qt::SkipEmptyParts);
    text=parts.size()>=2 ? parts.first().left(1)+parts.at(1).left(1) : text.left(2);
    p.setFont(fontPx(78,QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(avatar.rect(),Qt::AlignCenter,text.toUpper());
    p.end();
    return QIcon(avatar);
}

static QString dateLabel(const std::string& stamp) {
    auto date=QDateTime::fromString(qs(stamp),Qt::ISODate);
    if (!date.isValid()) return {};
    const auto days=date.date().daysTo(QDate::currentDate());
    if (days==0) return local("Сьогодні","Today");
    if (days==1) return local("Учора","Yesterday");
    if (days>1 && days<31) return local("%1 дн. тому","%1 days ago").arg(days);
    return date.date().toString("dd.MM.yyyy");
}

ProjectCard::ProjectCard(const core::ModHit& project,QWidget* parent)
    : QPushButton(parent),name(qs(project.title)),author(qs(project.author)),
      description(qs(project.description).simplified()),downloads(compactNumber(project.downloads)),
      follows(compactNumber(project.follows)),updated(dateLabel(project.updated)) {
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(name+" · "+author);
    setAccessibleDescription(description);
    setAttribute(Qt::WA_Hover);
    setObjectName("projectCard");
    setToolTip(Qt::convertFromPlainText(name+"\n"+description));
    favorite=new QPushButton(this);
    favorite->setObjectName("likeProject");
    favorite->setCheckable(true);
    favorite->setFixedSize(32,32);
    favorite->setToolTip(local("Вибране","Favorites"));
    favorite->setAccessibleName(favorite->toolTip());
    favorite->setCursor(Qt::PointingHandCursor);
    favorite->setIcon(QIcon(glyph(Heart,18)));
    connect(favorite,&QPushButton::toggled,this,[this](bool checked){
        favorite->setIcon(QIcon(glyph(Heart,18,checked?QColor("#ff829f"):QColor("#d9e4ee"))));
    });
    install=new QPushButton(local("Встановити","Install"),this);
    install->setObjectName("installProject");
    install->setAccessibleName(install->text()+" "+name);
    install->setCursor(Qt::PointingHandCursor);
    install->setFixedSize(132,32);
    QPixmap arrow(32,32);
    arrow.fill(Qt::transparent);
    QPainter pen(&arrow);
    pen.setRenderHint(QPainter::Antialiasing);
    pen.setPen(QPen(QColor("#082a1c"),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    pen.drawLine(16,4,16,20);
    pen.drawPolyline(QPolygonF{{9,13},{16,20},{23,13}});
    pen.drawPolyline(QPolygonF{{5,21},{5,27},{27,27},{27,21}});
    pen.end();
    arrow.setDevicePixelRatio(2);
    install->setIcon(QIcon(arrow));
    if (project.clientSide=="required" && project.serverSide=="required")
        tags.append(local("Клієнт і сервер","Client and server"));
    else if (project.serverSide=="unsupported") tags.append(local("Клієнт","Client"));
    else if (project.clientSide=="unsupported") tags.append(local("Сервер","Server"));
    else if (project.clientSide=="optional" && project.serverSide=="optional")
        tags.append(local("Клієнт або сервер","Client or server"));
    for (const auto& category:project.tags) {
        const auto tag=tagName(qs(category));
        if (!tag.isEmpty() && !tags.contains(tag)) tags.append(tag);
    }
}

void ProjectCard::setArtwork(const QIcon& icon) {
    image=icon.pixmap(QSize(192,192));
    update();
}

void ProjectCard::resizeEvent(QResizeEvent* event) {
    QPushButton::resizeEvent(event);
    favorite->move(width()-install->width()-54,14);
    install->move(width()-install->width()-16,14);
}

void ProjectCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    const bool compact=width()<754;
    const int side=compact?66:94;
    const int textX=16+side+15;
    const int right=width()-16;
    const int textW=right-182-textX;
    p.setPen(QPen(hasFocus()?QColor("#32d787"):underMouse()?QColor("#506262"):QColor("#353d44"),1));
    const int scheme=window()->property("scheme").toInt();
    const bool light=scheme==1;
    p.setBrush(QColor(light?(underMouse()?"#f1f7fe":"#ffffff"):
                      scheme==2?"#0c0c0c":scheme==3?"#203b2b":underMouse()?"#30383e":"#262d33"));
    p.drawRoundedRect(QRectF(.5,.5,width()-1,height()-10),13,13);
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(QRectF(16,16,side,side),12,12);
    p.setClipPath(clip);
    p.drawPixmap(QRect(16,16,side,side),image);
    p.restore();
    const auto titleFont=fontPx(19,QFont::Bold);
    p.setFont(titleFont);
    p.setPen(QColor(light?"#142335":"#f3f6f8"));
    int available=textW;
    if (!author.isEmpty() && textW>260) available-=qMin(123,textW/3);
    const auto shown=p.fontMetrics().elidedText(name,Qt::ElideRight,available);
    p.drawText(QRect(textX,12,textW,26),Qt::AlignLeft|Qt::AlignVCenter,shown);
    const int a=textX+p.fontMetrics().horizontalAdvance(shown)+9;
    p.setFont(fontPx(13));
    p.setPen(QColor(light?"#425776":"#afbbc5"));
    if (!author.isEmpty() && textX+textW-a>=56) {
        auto authorText=local("від ","by ")+author;
        p.drawText(QRect(a,13,textX+textW-a,26),Qt::AlignLeft|Qt::AlignVCenter,
                   p.fontMetrics().elidedText(authorText,Qt::ElideRight,textX+textW-a));
    }
    p.setFont(fontPx(14));
    p.setPen(QColor(light?"#314862":"#c7d1db"));
    QTextLayout lines(description,p.font());
    QTextOption wrap;
    wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    lines.setTextOption(wrap);
    lines.beginLayout();
    for (int i=0;i<2;++i) {
        auto line=lines.createLine();
        if (!line.isValid()) break;
        line.setLineWidth(textW);
        const auto content=i==0?description.left(line.textLength()):
            p.fontMetrics().elidedText(description.mid(line.textStart()),Qt::ElideRight,textW);
        p.drawText(QRect(textX,41+i*19,textW,19),Qt::AlignVCenter|Qt::AlignLeft,content);
    }
    lines.endLayout();
    p.setFont(fontPx(13,QFont::DemiBold));
    const QColor muted(light?"#425776":"#b4c0cb");
    p.setPen(muted);
    const int stats=right-p.fontMetrics().horizontalAdvance(downloads)-p.fontMetrics().horizontalAdvance(follows)-54;
    p.drawText(stats+19,70,downloads);
    p.drawText(right-p.fontMetrics().horizontalAdvance(follows),70,follows);
    p.save();
    p.translate(stats,57);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(muted,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawLine(7,1,7,10);
    p.drawPolyline(QPolygonF{{3,6},{7,10},{11,6}});
    p.drawPolyline(QPolygonF{{1,10},{1,14},{13,14},{13,10}});
    p.translate(35+p.fontMetrics().horizontalAdvance(downloads),0);
    QPainterPath heart;
    heart.moveTo(7,14);
    heart.cubicTo(-8,4,3,-2,7,4);
    heart.cubicTo(11,-2,22,4,7,14);
    p.drawPath(heart);
    p.restore();
    if (!updated.isEmpty()) {
        p.setFont(fontPx(12));
        const int tw=p.fontMetrics().horizontalAdvance(updated);
        p.drawPixmap(right-tw-20,92,glyph(Clock,14,muted));
        p.drawText(right-tw,104,updated);
    }
    int x=compact?16:textX;
    p.setFont(fontPx(12,QFont::DemiBold));
    for (int i=0;i<tags.size();++i) {
        int w=p.fontMetrics().horizontalAdvance(tags.at(i))+19;
        if (x+w>right-150) break;
        p.setBrush(QColor("#39434b"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(x,87,w,23),7,7);
        p.setPen(QColor("#d6e0e6"));
        p.drawText(QRect(x,87,w,23),Qt::AlignCenter,tags.at(i));
        x+=w+6;
    }
}
} // namespace desktopui
