#include "view.h"
#include <QColorDialog>
#include <QImageReader>
#include <QVariantAnimation>

using namespace desktopui;
using namespace extras;

namespace {
QString visual(const core::json& all,const QString& key,const char* property) {
    auto it=all.find(key.toStdString());
    if (it==all.end() || !it->is_object()) return {};
    return qs(core::dependencyId(*it,property));
}
QImage readArt(const QString& path,int maxSide) {
    if (path.isEmpty() || !QFileInfo(path).isFile()) return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto size=reader.size();
    if (size.isEmpty() || qint64(size.width())*size.height()>48000000) return {};
    if (qMax(size.width(),size.height())>maxSide)
        reader.setScaledSize(size.scaled(maxSide,maxSide,Qt::KeepAspectRatio));
    return reader.read();
}
QString imageDialog(QWidget* owner) {
    auto path=QFileDialog::getOpenFileName(owner,local("Зображення","Image"),{},"PNG, JPEG (*.jpg *.jpeg *.png)");
    if (!path.isEmpty() && readArt(path,128).isNull()) {
        error(owner,local("Вибери PNG або JPEG до 48 Мп.","Select a PNG or JPEG up to 48 MP."));
        return {};
    }
    return path;
}
}
QPixmap MainWindow::instanceIcon(const QString& id,int pixels) const {
    auto image=readArt(visual(covers,id,"icon"),2*pixels);
    if (image.isNull()) return tile(pixels,hue(id));
    QPixmap pixmap(pixels*2,pixels*2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    QPainterPath mask;
    mask.addRoundedRect(QRectF(pixmap.rect()),pixels*.42,pixels*.42);
    painter.setClipPath(mask);
    auto side=qMin(image.width(),image.height());
    painter.drawImage(pixmap.rect(),image,QRect((image.width()-side)/2,(image.height()-side)/2,side,side));
    painter.end();
    pixmap.setDevicePixelRatio(2);
    return pixmap;
}

void MainWindow::refreshCover() {
    const auto id=currentVersionId();
    desktop->banner->setPixmap(instanceIcon(id,64));
    auto picture=readArt(visual(covers,id,"cover"),2304);
    if (picture.isNull()) picture=readArt(backgroundPath,2304);
    if (picture.isNull()) picture=readArt(qs(core::u8(core::projectDir()/"background.jpg")),2304);
    if (picture.isNull()) {
        static const auto sky=horizon();
        picture=sky;
        if (id.startsWith("pack:") || themeIndex==3) {
            QPainter tint(&picture);
            tint.setCompositionMode(QPainter::CompositionMode_Screen);
            tint.fillRect(picture.rect(),QColor::fromHsv(themeIndex==3?122:hue(id),195,125,85));
        }
    }
    desktop->landscape->setImage(picture,shade,blur);
    if (auto* base=desktop->rail->findChild<QToolButton*>("baseGame");base && !id.startsWith("pack:"))
        base->setIcon(QIcon(instanceIcon(id,35)));
}

void MainWindow::editCover() {
    const auto id=currentVersionId();
    if (id.isEmpty() || locked()) return;
    QDialog dialog(this);
    dialog.setWindowTitle(ui->versionBox->currentText());
    dialog.setMinimumWidth(430);
    auto* form=new QFormLayout(&dialog);
    form->setContentsMargins(22,22,22,22);
    form->setSpacing(14);
    auto cover=visual(covers,id,"cover"),icon=visual(covers,id,"icon");
    auto row=[&](QString title,QString& value) {
        auto* line=new QHBoxLayout;
        auto* choose=actionButton("chooseArt",Brush);
        auto* clear=actionButton("defaultArt",Refresh);
        auto show=[&value,choose]{
            choose->setToolTip(value);
            choose->setText(value.isEmpty()?local("Вибрати файл","Choose file"):QFileInfo(value).fileName().left(23));
        };
        show();
        clear->setToolTip(local("Стандартне зображення","Use default image"));
        connect(choose,&QPushButton::clicked,&dialog,[&dialog,&value,show]{
            auto file=imageDialog(&dialog);
            if (!file.isEmpty()) {value=file;show();}
        });
        connect(clear,&QPushButton::clicked,&dialog,[&value,show]{value.clear();show();});
        line->addWidget(choose,1);line->addWidget(clear);
        form->addRow(title,line);
    };
    row(local("Обкладинка","Cover"),cover);
    row(local("Іконка","Icon"),icon);
    auto* group=new QLineEdit(visual(covers,id,"group"),&dialog);
    group->setMaxLength(28);
    group->setPlaceholderText(local("Без папки","Ungrouped"));
    if (id.startsWith("pack:")) form->addRow(local("Папка в меню","Sidebar folder"),group);
    else group->hide();
    auto* note=caption("detail",local("Файли залишаються на своїх місцях. Якщо перемістиш зображення, вибери його знову.",
        "Files stay in place. If you move an image, select it again."));
    note->setWordWrap(true);
    form->addRow(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!dialog.exec() || id!=currentVersionId()) return;
    covers[id.toStdString()]={{"icon",icon.toStdString()},{"cover",cover.toStdString()},
                              {"group",group->text().simplified().toStdString()}};
    saveConfig();
    rebuildRail();
    refreshCover();
}

void MainWindow::syncSidebar(bool animate) {
    auto* d=desktop;
    const bool fits=width()>=1080;
    if (animate && expanded && !fits) resize(1080,height());
    const int target=expanded && width()>=1080?184:76;
    d->fold->setToolTip(target==184?local("Згорнути меню","Collapse sidebar"):local("Розгорнути меню","Expand sidebar"));
    const bool narrow=width()-target<940;
    newsBtn->setVisible(!narrow);
    ui->chipJava->setVisible(!narrow);
    if (d->sidebarWidth==target && !animate) {
        for (auto* b:d->navigation) b->setText(b->toolTip());
        return;
    }
    d->sidebarWidth=target;
    for (auto* anim:ui->sidebar->findChildren<QVariantAnimation*>("railAnimation")) {
        anim->stop();anim->deleteLater();
    }
    auto resizeRail=[this,d,target](int width) {
        ui->sidebar->setFixedWidth(width);
        const bool full=width==184 && target==184;
        auto adjust=[full](QToolButton* b) {
            b->setToolButtonStyle(full?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly);
            b->setFixedWidth(full?156:48);
            const auto text=b->objectName()=="baseGame"?b->property("instance").toString():b->toolTip();
            b->setText(b->fontMetrics().elidedText(text,Qt::ElideRight,full?104:150));
        };
        for (auto* b:d->navigation) adjust(b);
        adjust(d->add);
        for (auto* b:d->rail->findChildren<QToolButton*>()) adjust(b);
        for (auto* title:d->rail->findChildren<QLabel*>("groupTitle")) title->setVisible(full);
    };
    if (!animate) {resizeRail(target);return;}
    auto* anim=new QVariantAnimation(ui->sidebar);
    anim->setObjectName("railAnimation");
    anim->setStartValue(ui->sidebar->width());anim->setEndValue(target);
    anim->setDuration(200);anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim,&QVariantAnimation::valueChanged,this,[resizeRail](QVariant v){resizeRail(v.toInt());});
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::setupAppearance() {
    auto* d=desktop;
    auto* tabs=d->settings=new QTabWidget;
    tabs->setObjectName("preferenceTabs");
    auto page=[tabs](Mark mark){
        auto* area=new QWidget;
        auto* layout=new QVBoxLayout(area);
        layout->setContentsMargins(18,22,18,18);layout->setSpacing(16);
        tabs->addTab(area,QIcon(glyph(mark,17)),QString());
        return layout;
    };
    auto* appearance=page(Brush);
    auto* form=new QGridLayout;
    form->setHorizontalSpacing(16);form->setVerticalSpacing(18);
    appearance->addLayout(form);
    form->addWidget(d->lookTitle=caption("sectionHeading"),0,0,1,3);
    form->addWidget(d->schemeLabel=caption("detail"),1,0);
    d->themes=new QComboBox;
    d->themes->setObjectName("themePicker");
    d->themes->addItems({"","","AMOLED","Minecraft"});
    form->addWidget(d->themes,1,1);
    form->addWidget(d->color=actionButton("accentColor",Brush),1,2);
    form->addWidget(d->shadeLabel=caption("detail"),2,0);
    form->addWidget(d->opacity=new QSlider(Qt::Horizontal),2,1,1,2);
    d->opacity->setRange(5,65);
    form->addWidget(d->blurLabel=caption("detail"),3,0);
    form->addWidget(d->soften=new QSlider(Qt::Horizontal),3,1,1,2);
    d->soften->setRange(0,20);
    form->addWidget(d->wallpaper=actionButton("wallpaper",Folder),4,0);
    form->addWidget(d->editArt=actionButton("editCover",Layers),4,1);
    form->addWidget(d->resetLook=actionButton("resetAppearance",Refresh),4,2);
    form->setColumnStretch(1,1);
    appearance->addWidget(d->lookHint=caption("detail"));
    d->lookHint->setWordWrap(true);
    appearance->addStretch();
    auto* general=page(Sliders);
    auto* files=page(Folder);
    auto* integrations=page(Settings);
    // Reparent existing Designer controls with their signal connections intact.
    auto* layout=ui->pageSettingsLayout;
    while (layout->count()>1) {
        auto* item=layout->takeAt(1);
        if (item->layout()) {
            if (item->layout()==ui->settingsTopRow) general->addLayout(item->layout());
            else integrations->addLayout(item->layout());
        } else delete item;
    }
    general->addWidget(d->backupCheck=new QCheckBox);
    general->addStretch();
    files->addWidget(ui->cardFiles);
    files->addWidget(ui->cardRecent,1);
    integrations->addStretch();
    layout->addWidget(tabs,1);
    connect(d->themes,&QComboBox::currentIndexChanged,this,[this](int n){
        themeIndex=n;setAccent(accent);refreshCover();saveConfig();
    });
    connect(d->backupCheck,&QCheckBox::toggled,this,[this](bool enabled){autoBackup=enabled;saveConfig();});
    auto filter=[this,d]{
        shade=100-d->opacity->value();blur=d->soften->value();
        d->landscape->setFilter(shade,blur);
        translateAppearance();
    };
    for (auto* slider:{d->opacity,d->soften}) {
        connect(slider,&QSlider::valueChanged,this,filter);
        connect(slider,&QSlider::sliderReleased,this,&MainWindow::saveConfig);
    }
    connect(d->color,&QPushButton::clicked,this,[this]{
        auto c=QColorDialog::getColor(QColor(accent),this);
        if (c.isValid()) {setAccent(c.name());translateAppearance();saveConfig();}
    });
    connect(d->wallpaper,&QPushButton::clicked,this,[this]{
        auto file=imageDialog(this);
        if (!file.isEmpty()) {backgroundPath=file;refreshCover();translateAppearance();saveConfig();}
    });
    connect(d->editArt,&QPushButton::clicked,this,&MainWindow::editCover);
    connect(d->resetLook,&QPushButton::clicked,this,[this]{
        backgroundPath.clear();shade=76;blur=0;themeIndex=0;
        setAccent("#22d65f");translateAppearance();refreshCover();saveConfig();
    });
}

void MainWindow::translateAppearance() {
    auto* d=desktop;
    QSignalBlocker a(d->themes),b(d->opacity),c(d->soften),e(d->backupCheck);
    d->settings->setTabText(0,local("Вигляд","Appearance"));
    d->settings->setTabText(1,local("Гра й мова","Game & language"));
    d->settings->setTabText(2,local("Файли","Files"));
    d->settings->setTabText(3,local("Інтеграції","Integrations"));
    d->lookTitle->setText(local("Персоналізація","Personalization"));
    d->schemeLabel->setText(local("Тема","Theme"));
    d->themes->setItemText(0,local("Темна","Dark"));
    d->themes->setItemText(1,local("Світла","Light"));
    d->themes->setCurrentIndex(themeIndex);
    d->color->setText(local("Акцент  ","Accent  ")+accent.toUpper());
    d->opacity->setValue(100-shade);d->soften->setValue(blur);
    d->shadeLabel->setText(local("Прозорість затемнення · %1%","Overlay transparency · %1%").arg(100-shade));
    d->blurLabel->setText(local("Розмиття · %1","Blur · %1").arg(blur));
    d->wallpaper->setText(local("Вибрати фон","Select background"));
    d->editArt->setText(local("Оформлення збірки","Instance artwork"));
    d->resetLook->setText(local("Скинути вигляд","Reset appearance"));
    d->lookHint->setText(local("На головній обкладинка збірки має пріоритет над загальним фоном. Скидання зберігає оформлення окремих збірок.",
        "An instance cover takes priority over the global background. Reset keeps individual artwork.")+
        (backgroundPath.isEmpty()?QString():"\n"+QFileInfo(backgroundPath).fileName().left(55)));
    d->backupCheck->setText(local("Копіювати світи перед кожним запуском гри","Back up worlds before every launch"));
    d->backupCheck->setChecked(autoBackup);
    settingsBtn->setText(local("Microsoft, Discord та оновлення","Microsoft, Discord & updates"));
}
