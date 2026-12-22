#pragma once
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

// Vector controls are drawn at double resolution for Retina displays.
namespace artwork {
enum Mark { Home, Layers, Cube, User, Console, Settings, Add, World, Camera, Folder,
            Sliders, Clock, History, Play, Arrow, Back, News, Server, Save, Search,
            Chip, Sun, Brush, Refresh, Puzzle, Heart, Bell, MenuLines, Shield, Down };

inline QPixmap glyph(Mark mark, int size, QColor ink=QColor("#e3e8f0")) {
    QPixmap image(size*2,size*2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size/12.,size/12.);
    p.setPen(QPen(ink,1.85,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto stroke=[&](std::initializer_list<QPointF> a){ p.drawPolyline(a.begin(),int(a.size())); };
    auto line=[&](int a,int b,int c,int d){p.drawLine(a,b,c,d);};
    auto box=[&](int x,int y,int w,int h,int r=2){p.drawRoundedRect(QRectF(x,y,w,h),r,r);};
    auto circle=[&](int x,int y,int r){p.drawEllipse(QPointF(x,y),r,r);};
    switch (mark) {
    case MenuLines: line(3,5,21,5);line(3,12,16,12);line(3,19,21,19);break;
    case Shield: stroke({{12,2},{21,6},{20,14},{17,19},{12,22},{7,19},{4,14},{3,6},{12,2}});
        stroke({{8,12},{11,15},{16,9}});break;
    case Home: stroke({{3,10},{12,3},{21,10},{21,20},{15,20},{15,14},{9,14},{9,20},{3,20},{3,10}}); break;
    case Cube: stroke({{12,2},{21,7},{21,17},{12,22},{3,17},{3,7},{12,2}});
        stroke({{3,7},{12,12},{21,7}}); line(12,12,12,22); break;
    case Layers: stroke({{2,7},{12,2},{22,7},{12,12},{2,7}});
        for (int y:{12,17}) stroke({{2,y*1.},{12,y+5.},{22,y*1.}}); break;
    case User: circle(12,8,4); p.drawArc(QRect(4,15,16,12),0,180*16); break;
    case Console: box(2,4,20,16,3); stroke({{6,9},{9,12},{6,15}});line(13,15,17,15);break;
    case Settings: circle(12,12,3);p.translate(12,12);
        for(int i=0;i<8;++i) {
            stroke({{-3.06,-7.39},{-2,-8},{-1.6,-10},{1.6,-10},{2,-8},{3.06,-7.39}});
            p.rotate(45);
        } break;
    case Add: line(5,12,19,12);line(12,5,12,19);break;
    case World: circle(12,12,10);p.drawEllipse(QRectF(8,2,8,20));line(2,12,22,12);break;
    case Camera: box(2,4,20,16);circle(8,9,1);
        stroke({{3,17},{8,13},{11,16},{16,10},{22,16}});break;
    case Folder: stroke({{2,6},{4,4},{10,4},{12,7},{20,7},{22,9},{22,18},{20,20},{4,20},{2,18},{2,6}});
        line(3,10,21,10);break;
    case Sliders: for(int i=0;i<3;++i){int x=i==1?15:8,y=5+i*7; line(3,y,x-2,y);circle(x,y,2);line(x+2,y,21,y);}break;
    case Clock: case History:
        if (mark==Clock) circle(12,12,9);
        else {p.drawArc(QRect(3,3,18,18),-160*16,317*16);stroke({{2,4},{2,9},{7,9}});}
        stroke({{12,7},{12,12},{16,14}}); break;
    case Play: p.setPen(Qt::NoPen);p.setBrush(ink);
        p.drawPolygon(QPolygonF{{6,3},{21,12},{6,21}});break;
    case Back: case Arrow:
        if (mark==Back){p.translate(24,24);p.rotate(180);}
        line(3,12,20,12);stroke({{14,6},{20,12},{14,18}});break;
    case News: box(3,3,18,18);box(7,7,4,5,0);line(15,8,17,8);line(15,12,17,12);line(7,16,17,16);break;
    case Server: for (int y:{4,14}) {box(3,y,18,6);line(7,y+3,8,y+3);}break;
    case Save: stroke({{7,19},{3,17},{2,13},{4,10},{6,9},{8,5},{12,4},{16,5},{18,9},{21,10},{22,14},{21,17},{17,19}});
        line(12,11,12,21);stroke({{8,15},{12,11},{16,15}});break;
    case Search: circle(10,10,7);line(15,15,21,21);break;
    case Chip: box(5,5,14,14);box(9,9,6,6,1);
        for (int i:{8,12,16}){line(2,i,5,i);line(19,i,22,i);line(i,2,i,5);line(i,19,i,22);}break;
    case Sun: circle(12,12,5);p.translate(12,12);
        for(int i=0;i<8;++i){line(0,8,0,10);p.rotate(45);} break;
    case Brush: stroke({{9,13},{18,3},{21,5},{12,16},{9,13}});
        stroke({{9,13},{6,14},{5,18},{3,21},{9,20},{12,16}});break;
    case Refresh: p.drawArc(QRect(3,3,18,18),50*16,308*16);stroke({{21,3},{21,9},{15,9}});break;
    case Puzzle: {
        QPainterPath path;
        path.moveTo(4,6);path.lineTo(9,6);path.cubicTo(7,0,17,0,15,6);
        path.lineTo(19,6);path.lineTo(19,10);path.cubicTo(24,8,24,17,19,15);
        path.lineTo(19,20);path.lineTo(14,20);path.cubicTo(16,14,7,14,9,20);
        path.lineTo(4,20);path.lineTo(4,15);path.cubicTo(10,17,10,8,4,10);path.closeSubpath();
        p.drawPath(path);break;
    }
    case Heart: {
        QPainterPath path;
        path.moveTo(12,21);path.cubicTo(-9,7,8,-1,12,7);
        path.cubicTo(16,-1,33,7,12,21);p.drawPath(path);break;
    }
    case Bell:
        p.drawArc(QRectF(5,4,14,13),0,180*16);
        stroke({{5,10},{5,14},{3,17},{21,17},{19,14},{19,10}});
        line(12,2,12,4);line(11,20,13,20);break;
    case Down: stroke({{5,9},{12,16},{19,9}});break;
    }
    p.end();
    image.setDevicePixelRatio(2);
    return image;
}

// Isometric tile with three individually shaded faces. Negative hue selects the grass tile.
inline QPixmap tile(int size,int hue=-1) {
    QPixmap out(size*2,size*2);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.scale(size/16.,size/16.);
    QRandomGenerator noise(4321);
    for(int side=0;side<3;++side) {
        p.save();
        if(side==0) p.setTransform(QTransform(1.8,.86,-1.8,.86,16,1),true);
        if(side==1) p.setTransform(QTransform(1.8,.86,0,2,1.6,7.88),true);
        if(side==2) p.setTransform(QTransform(1.8,-.86,0,2,16,14.76),true);
        for(int x=0;x<8;++x) {
            int edge=2+noise.bounded(2);
            for(int y=0;y<8;++y) {
                const bool grass=side==0||y<edge;
                QColor c=hue<0 ? (grass?QColor("#87da56"):QColor("#b08058")) :
                      QColor::fromHsv(hue,grass?145:174,grass?244:205);
                const int v=(side==0?105:side==1?83:63)+noise.bounded(25)-12;
                c.setRgb(qMin(255,c.red()*v/100),qMin(255,c.green()*v/100),qMin(255,c.blue()*v/100));
                p.fillRect(QRectF(x,y,1.03,1.03),c);
            }
        }
        p.restore();
    }
    p.end();
    out.setDevicePixelRatio(2);
    return out;
}

// Original pixel landscape used while the selected instance has no screenshots.
inline QImage dusk() {
    constexpr int w=192,h=240;
    QImage image(w,h,QImage::Format_RGB32);
    QPainter p(&image);
    QRandomGenerator rng(153);
    QLinearGradient sky(0,0,0,162);
    sky.setColorAt(0,QColor("#1c2250"));sky.setColorAt(.36,QColor("#6b5cac"));
    sky.setColorAt(.60,QColor("#e08199"));sky.setColorAt(.79,QColor("#ffbf86"));sky.setColorAt(1,QColor("#c975ab"));
    p.fillRect(image.rect(),sky);
    for(int i=0;i<80;++i) {
        int x=rng.bounded(w),y=rng.bounded(85);
        p.fillRect(x,y,1,1,QColor(244,242,255,rng.bounded(165)+80));
        if(i%11==0) {p.fillRect(x-1,y,3,1,QColor(255,238,225,190));p.fillRect(x,y-1,1,3,QColor(255,211,243,190));}
    }
    QRadialGradient glow(116,99,66);
    glow.setColorAt(0,QColor(255,224,140,214));glow.setColorAt(1,QColor(255,155,141,0));
    p.fillRect(image.rect(),glow);
    p.fillRect(103,86,26,26,QColor("#fff6bc"));
    for(int i=0;i<17;++i) {
        int x=rng.bounded(w+40)-40,y=38+rng.bounded(71);
        QColor cloud(255,188,199,35+y);
        p.fillRect(x,y,rng.bounded(47)+10,2,cloud);
        p.fillRect(x+6,y-2,rng.bounded(20)+7,2,cloud);
        p.fillRect(x+11,y-4,6,2,cloud);
        p.fillRect(x-8,y+4,rng.bounded(22)+3,1,cloud);
    }
    for(int layer=0;layer<4;++layer) {
        const QColor rock[]={"#b2769c","#855d95","#55487d","#343966"};
        int delta=0;
        for(int x=0;x<w;x+=2) {
            delta=std::clamp(delta+rng.bounded(5)-2,-4,4);
            int y=120+layer*10-int(std::abs(x-110)*.26+std::sin(x*.082+layer*3)*7+std::sin(x*.27+layer)*2)+delta;
            p.fillRect(x,y,2,166-y,rock[layer]);
            if(layer==0 && x<70) p.fillRect(x,y,2,rng.bounded(5)+1,QColor("#f2b1bb"));
        }
    }
    auto pine=[&](int x,int floor,int height,QColor color) {
        p.fillRect(x-1,floor-height,2,height,color);
        for (int k=3;k<height*9/10;k+=2) {
            int half=k/7+(k%11)/3;
            p.fillRect(x-half,floor-height+k,half*2+1,2,color);
        }
    };
    for(int i=0;i<64;++i) {
        int x=rng.bounded(w);
        pine(x,164,rng.bounded(18)+7+std::abs(x-105)/5,QColor("#242a50"));
    }
    p.fillRect(0,162,w,4,QColor("#292b55"));
    for(int y=166;y<h;++y) {
        int shift=rng.bounded(9)-4;
        for(int x=0;x<w;x++) {
            auto c=image.pixelColor(std::clamp(x+shift,0,w-1),330-y);
            p.fillRect(x,y,1,1,c);
        }
        p.fillRect(0,y,w,1,QColor(37,29,81,45+rng.bounded(45)));
        p.fillRect(101+rng.bounded(28),y,rng.bounded(22)+2,1,QColor(255,179,120,rng.bounded(165)));
    }
    for(int side:{0,1}) {
        for(int j=0;j<10;++j) {
            int span=40-j*3+side*11;
            p.fillRect(side?w-span:0,158+j*4,span,4,QColor("#141d36"));
        }
        for(int i=0;i<8;++i) {
            int dx=rng.bounded(40);
            pine(side?w-dx:dx,167+rng.bounded(11),106-dx*2+rng.bounded(23),QColor("#131d37"));
        }
    }
    // Lanterns in a little cabin beside the lake.
    p.fillRect(26,157,55,6,QColor("#191b36"));p.fillRect(31,153,42,4,QColor("#201d35"));
    p.fillRect(38,136,32,19,QColor("#382441"));p.fillRect(56,136,14,19,QColor("#231935"));
    for(int i=0;i<7;++i) p.fillRect(34+i*2,138-i*2,40-i*4,2,i<2?QColor("#171933"):QColor("#4b2a4a"));
    p.fillRect(38,135,17,2,QColor("#b55758"));p.fillRect(60,121,4,9,QColor("#43243f"));
    for(int i=0;i<4;++i) p.fillRect(60+i*3,117-i*4,5,3,QColor(254,202,170,116-i*20));
    for(int x:{40,46,52,61}) {
        p.fillRect(x,142,4,x==52?12:7,QColor("#ffb851"));
        p.fillRect(x,142,3,4,QColor("#fff6a2"));
        p.fillRect(x,145,4,1,QColor("#8c4535"));
        p.fillRect(x,166+rng.bounded(6),4,1,QColor("#ec9964"));
    }
    p.end();
    return image;
}

// A low resolution horizon rendered once. Nearest-neighbour scaling keeps the ridges crisp.
inline QImage horizon() {
    constexpr int w=704,h=448;
    QImage img(w,h,QImage::Format_RGB32);
    QPainter p(&img);
    QRandomGenerator random(680);
    QLinearGradient sky(0,0,0,265);
    sky.setColorAt(0,QColor("#0a1126"));
    sky.setColorAt(.36,QColor("#18274a"));
    sky.setColorAt(.67,QColor("#425c8c"));
    sky.setColorAt(1,QColor("#f0abb2"));
    p.fillRect(img.rect(),sky);
    for(int x=0;x<w;++x) {
        double u=x/double(w);
        const int y=int(61+22*std::cos(11*u)+17*std::cos(19*u));
        const double k=std::pow(std::sin(3.14159*u),2);
        const int bright=int((80+random.bounded(24)+22*std::sin(23*u))*k);
        QLinearGradient ribbon(0,y-62,0,y+32);
        ribbon.setColorAt(0,QColor(70,78,255,0));
        ribbon.setColorAt(.55,QColor(44,218,195,bright/2));
        ribbon.setColorAt(.77,QColor(58,253,205,bright));
        ribbon.setColorAt(1,QColor(50,205,237,0));
        p.fillRect(x,y-62,1,95,ribbon);
    }
    for (int i=0;i<490;++i) {
        int x=random.bounded(w), y=random.bounded(148);
        p.fillRect(x,y,1,1,QColor(220,243,255,random.bounded(130)+40));
        if(i%44==0) {
            p.fillRect(x-1,y,3,1,QColor(200,240,255,174));
            p.fillRect(x,y-1,1,3,QColor(200,240,255,174));
        }
    }
    for (int layer=0;layer<4;++layer) {
        int offset=0;
        const QColor rock[]={"#635b88","#414d78","#263956","#17293f"};
        const QColor frost[]={"#eda9b7","#9fa2ca","#6484aa","#375979"};
        for(int x=0;x<w;x+=3) {
            offset=std::clamp(offset+random.bounded(7)-3,-8,8);
            const int y=int(174+layer*24-std::abs(x-355)*.13+
                17*std::sin(.034*x+layer*4)+8*std::sin(.071*x+layer)+offset);
            p.fillRect(x,y,3,h-y,rock[layer]);
            p.fillRect(x,y,3,random.bounded(4)+1,frost[layer]);
            if (x%15==0) p.fillRect(x,y+3,3,random.bounded(36),QColor(10,19,38,34));
        }
    }
    for (int i=0;i<160;++i) {
        int x=random.bounded(w), y=272+random.bounded(70), height=random.bounded(78)+24;
        for (int k=0;k<height;k+=4) {
            int dx=k/6+random.bounded(3);
            p.fillRect(x-dx,y-height+k,2*dx+1,5,QColor("#101c31"));
        }
    }
    QLinearGradient shadow(0,0,0,h);
    shadow.setColorAt(0,QColor(8,14,26,120));
    shadow.setColorAt(.29,QColor(8,14,26,48));
    shadow.setColorAt(.70,QColor(8,14,26,95));
    shadow.setColorAt(1,QColor(8,14,26,240));
    p.fillRect(img.rect(),shadow);
    p.end();
    return img;
}
} // namespace artwork
