#pragma once
#include <QWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QImageReader>
#include <QVector3D>
#include <algorithm>
#include <cmath>

// Орфографічна проєкція шести частин тіла. Текстуру читаємо з локального PNG.
class SkinView : public QWidget {
    QImage image;
    double yaw = -.42;
    double lastX = 0;
    struct Face { QPointF a,b,c; QRect uv; double z; int shade; };
protected:
    void mousePressEvent(QMouseEvent* e) override { lastX=e->position().x(); }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (e->buttons() & Qt::LeftButton) {
            yaw+=(e->position().x()-lastX)*.035;
            lastX=e->position().x();
            update();
        }
    }
    void paintEvent(QPaintEvent*) override {
        if (image.isNull()) return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform,false);
        painter.translate(width()/2.,height()/2.);
        const double scale=std::min(width()/22.,height()/36.);
        painter.scale(scale,scale);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0,0,0,90));
        painter.drawEllipse(QRectF(-8,15,16,2));
        std::vector<Face> faces;
        using V=QVector3D;
        auto turn=[&](V p){
            double x=p.x()*std::cos(yaw)+p.z()*std::sin(yaw);
            double z=-p.x()*std::sin(yaw)+p.z()*std::cos(yaw);
            return V(float(x),float(p.y()*.99+z*.14),float(z*.99-p.y()*.14));
        };
        auto cuboid=[&](int u,int v,int x,int y,int w,int h,int d,float pad=0.f) {
            float l=x-pad, r=x+w+pad, t=y-pad, b=y+h+pad, f=d*.5f+pad;
            auto add=[&](V p,V q,V s,QRect rect,int shade) {
                auto A=turn(p), B=turn(q), C=turn(s);
                if (V::crossProduct(B-A,C-A).z()<=0) return;
                faces.push_back({A.toPointF(),B.toPointF(),C.toPointF(),rect,(B.z()+C.z())*.5,shade});
            };
            add({l,t,f},{r,t,f},{l,b,f},{u+d,v+d,w,h},0);
            add({r,t,-f},{l,t,-f},{r,b,-f},{u+2*d+w,v+d,w,h},22);
            add({l,t,-f},{l,t,f},{l,b,-f},{u,v+d,d,h},50);
            add({r,t,f},{r,t,-f},{r,b,f},{u+d+w,v+d,d,h},40);
            add({l,t,-f},{r,t,-f},{l,t,f},{u+d,v,w,d},5);
        };
        cuboid(0,0,-4,-16,8,8,8);
        cuboid(16,16,-4,-8,8,12,4);
        cuboid(40,16,-8,-8,4,12,4);
        cuboid(32,48,4,-8,4,12,4);
        cuboid(0,16,-4,4,4,12,4);
        cuboid(16,48,0,4,4,12,4);
        cuboid(32,0,-4,-16,8,8,8,.35f);
        cuboid(16,32,-4,-8,8,12,4,.20f);
        cuboid(40,32,-8,-8,4,12,4,.20f);
        cuboid(48,48,4,-8,4,12,4,.20f);
        cuboid(0,32,-4,4,4,12,4,.20f);
        cuboid(0,48,0,4,4,12,4,.20f);
        std::stable_sort(faces.begin(),faces.end(),[](auto& a,auto& b){return a.z<b.z;});
        for (auto& face:faces) {
            QPointF x=(face.b-face.a)/face.uv.width(), y=(face.c-face.a)/face.uv.height();
            painter.save();
            painter.setWorldTransform(QTransform(x.x(),x.y(),y.x(),y.y(),face.a.x(),face.a.y()),true);
            QRect dest(QPoint(0,0),face.uv.size());
            painter.drawImage(dest,image,face.uv);
            if (face.shade && face.uv.y()<32 && face.uv.x()<32)
                painter.fillRect(dest,QColor(0,0,0,face.shade));
            painter.restore();
        }
    }
public:
    explicit SkinView(QWidget* p):QWidget(p) { setMinimumSize(105,130); setCursor(Qt::OpenHandCursor); }
    void setTexture(const QImage& img) { image=img; update(); }
    bool load(const QString& path) {
        if (path.isEmpty()) { image={}; update(); return true; }
        QImageReader reader(path,"png");
        if (reader.size()!=QSize(64,64)) return false;
        auto next=reader.read();
        if (next.isNull()) return false;
        image=next;
        update();
        return true;
    }
};
