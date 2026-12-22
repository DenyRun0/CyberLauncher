#include "view.h"
#include <QFileInfo>
#include <QRegularExpression>
#include <QSpinBox>

using namespace extras;
using namespace desktopui;

void MainWindow::activateInstance(const QString& id) {
    if (locked()) return;
    const int index=ui->versionBox->findData(id);
    if (index<0) return;
    ui->versionBox->setCurrentIndex(index);
    if (!id.startsWith("pack:")) ui->loaderBox->setCurrentIndex(desktop->lastQuickLoader);
    ui->navPlay->click();
    saveConfig();
}

void MainWindow::rebuildRail() {
    auto* d=desktop;
    while (auto* item=d->tiles->takeAt(0)) {
        if (auto* w=item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    auto* box=ui->versionBox;
    auto add=[this,d](const QString& id,const QString& name) {
        auto* button=new QToolButton;
        button->setProperty("instance",id);
        if (!id.startsWith("pack:")) button->setObjectName("baseGame");
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setIcon(QIcon(instanceIcon(id,35)));
        button->setIconSize({35,35});
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedSize(48,48);
        d->tiles->addWidget(button,0,Qt::AlignHCenter);
        connect(button,&QToolButton::clicked,this,[this,button]{
            activateInstance(button->property("instance").toString());
            button->setChecked(true);
        });
    };
    // Keep a way back to a regular release even when a pack is selected.
    QString standard;
    if (box->findData(d->lastQuickVersion)>=0) standard=d->lastQuickVersion;
    for (int i=0;i<box->count();++i) {
        auto id=box->itemData(i).toString();
        if (!id.startsWith("pack:") && (standard.isEmpty() || id==currentVersionId())) standard=id;
    }
    if (!standard.isEmpty()) add(standard,local("Звичайна версія","Quick launch")+" · "+standard);
    QMap<QString,QList<int>> groups;
    for (int i=0;i<box->count();++i) {
        auto id=box->itemData(i).toString();
        if (!id.startsWith("pack:")) continue;
        auto entry=covers.find(id.toStdString());
        QString group=entry==covers.end()?QString():qs(core::dependencyId(*entry,"group"));
        groups[group].append(i);
    }
    for (auto it=groups.cbegin();it!=groups.cend();++it) {
        if (!it.key().isEmpty()) {
            auto* label=caption("groupTitle");
            label->setToolTip(it.key());
            label->setText(label->fontMetrics().elidedText(it.key(),Qt::ElideRight,144));
            d->tiles->addWidget(label);
        }
        for (int i:it.value()) add(box->itemData(i).toString(),box->itemData(i,Qt::UserRole+2).toString());
    }
    d->sidebarWidth=0;
    syncSidebar();
    d->tiles->addStretch();
    d->active.clear();
}

void MainWindow::editInstance(bool edit) {
    Target current;
    if (locked() || !currentTarget(current)) return;
    const auto original=currentVersionId();
    edit=edit && current.isPack;
    QDialog dialog(this);
    dialog.setObjectName("instanceEditor");
    dialog.setWindowTitle(edit?local("Змінити збірку","Edit instance"):local("Нова збірка","Create instance"));
    dialog.setMinimumWidth(464);
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(24,21,24,23);
    layout->setSpacing(16);
    auto* head=new QHBoxLayout;
    auto* icon=new QLabel;
    icon->setPixmap(tile(50,edit?hue(original):180));
    head->addWidget(icon);
    head->addSpacing(7);
    head->addWidget(caption("dialogHeading",dialog.windowTitle()),1);
    layout->addLayout(head);
    auto* form=new QFormLayout;
    form->setSpacing(13);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto* title=new QLineEdit;
    title->setObjectName("instanceName");
    title->setPlaceholderText(local("Наприклад, Виживання","For example, Survival"));
    title->setMaxLength(60);
    if (edit) title->setText(qs(current.packName));
    auto* versions=new QComboBox;
    versions->setObjectName("instanceVersion");
    for (int i=0;i<ui->versionBox->count();++i) {
        auto id=ui->versionBox->itemData(i).toString();
        if (!id.startsWith("pack:")) versions->addItem(id);
    }
    if (versions->findText(qs(current.mc))<0) versions->addItem(qs(current.mc));
    versions->setCurrentText(qs(current.mc));
    auto* loaders=new QComboBox;
    loaders->setObjectName("instanceLoader");
    loaders->addItems({"Vanilla","Fabric","Forge","NeoForge"});
    loaders->setCurrentIndex(int(current.loader));
    new Chevron(versions);
    new Chevron(loaders);
    auto* ram=new QSpinBox;
    ram->setObjectName("instanceMemory");
    ram->setRange(0,ui->ramSpin->maximum());
    ram->setSpecialValueText(local("Як у налаштуваннях","Use launcher default"));
    ram->setSuffix(local(" ГБ"," GB"));
    ram->setValue(edit?ui->versionBox->currentData(Qt::UserRole+4).toInt():0);
    form->addRow(local("Назва","Name"),title);
    form->addRow("Minecraft",versions);
    form->addRow(local("Завантажувач","Loader"),loaders);
    form->addRow(local("Пам’ять","Memory"),ram);
    layout->addLayout(form);
    auto* duplicate=new QCheckBox(local("Скопіювати моди й налаштування без світів",
                                        "Copy add-ons and settings, excluding worlds"));
    duplicate->setVisible(!edit && QDir(qs(core::u8(current.dir))).exists());
    layout->addWidget(duplicate);
    auto* note=caption("detail",edit?local("Щоб змінити версію, створи нову збірку.","Create a new instance to change versions."):
        local("Збірка матиме окрему папку зі світами й модами.","The instance will have its own saves and mods."));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Cancel)->setText(local("Скасувати","Cancel"));
    auto* ok=buttons->addButton(edit?local("Зберегти","Save"):local("Створити","Create"),QDialogButtonBox::AcceptRole);
    ok->setObjectName("saveInstance");
    ok->setDefault(true);
    layout->addWidget(buttons);
    auto validate=[=] {
        auto name=title->text().trimmed();
        ok->setEnabled(!name.isEmpty() && !versions->currentText().isEmpty());
        bool fixed=edit || duplicate->isChecked();
        versions->setDisabled(fixed);
        loaders->setDisabled(fixed);
        if (duplicate->isChecked()) {
            versions->setCurrentText(qs(current.mc));
            loaders->setCurrentIndex(int(current.loader));
        }
    };
    connect(duplicate,&QCheckBox::toggled,&dialog,validate);
    connect(title,&QLineEdit::textChanged,&dialog,validate);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    validate();
    title->setFocus();
    if (!dialog.exec() || locked() || original!=currentVersionId()) return;
    auto name=title->text().trimmed().toStdString();
    auto version=versions->currentText().toStdString();
    auto loader=static_cast<core::Loader>(loaders->currentIndex());
    auto copied=duplicate->isChecked();
    auto memory=ram->value();
    extraBusy=true;
    sh.st.setText(local("Зберігаю збірку…","Saving instance…").toStdString());
    background(this,[=] {
        if (edit) {
            auto slug=original.mid(5).toStdString();
            core::editProfile(slug,name,memory);
            return slug;
        }
        return core::createProfile(name,version,loader,memory,
            copied?current.dir:core::fs::path{},copied?current.loaderVersion:std::string{});
    },[this](const std::string& slug) {
        extraBusy=false;
        fillVersionBox("pack:"+qs(slug));
        refreshInstalledPacks();
        previousContext.clear();
        ui->navPlay->click();
        sh.st.setText({});
        saveConfig();
    },[this](QString msg){extraBusy=false;sh.st.setText(msg.toStdString());error(this,msg);});
}

void MainWindow::setupWorlds() {
    auto* d=desktop;
    auto* page=new QWidget;
    auto* layout=new QVBoxLayout(page);
    layout->setContentsMargins(26,22,26,22);
    layout->setSpacing(14);
    auto* header=new QHBoxLayout;
    header->addWidget(d->worldTitle=caption("dialogHeading"),1);
    header->addWidget(d->worldFolder=actionButton("worldFolder",Folder));
    header->addWidget(d->backupWorlds=actionButton("backupWorlds",Save));
    layout->addLayout(header);
    layout->addWidget(d->worldFilter=new QLineEdit);
    d->worldFilter->setClearButtonEnabled(true);
    d->worldFilter->addAction(QIcon(glyph(Search,16)),QLineEdit::LeadingPosition);
    layout->addWidget(d->worlds=new QListWidget,1);
    d->worlds->setObjectName("worlds");
    d->worlds->setIconSize({44,44});
    d->worlds->setAlternatingRowColors(false);
    auto* actions=new QHBoxLayout;
    actions->addWidget(d->worldInfo=caption("detail"),1);
    d->worldInfo->setWordWrap(true);
    actions->addWidget(d->openWorld=actionButton("openWorld",Folder));
    actions->addWidget(d->playWorld=actionButton("playWorld",Play));
    layout->addLayout(actions);
    ui->stack->addWidget(page);
    connect(d->worldFilter,&QLineEdit::textChanged,this,[d](const QString& text) {
        for (int i=0;i<d->worlds->count();++i) {
            auto* row=d->worlds->item(i);
            row->setHidden(!row->data(Qt::UserRole).toString().contains(text,Qt::CaseInsensitive));
        }
    });
    connect(d->backupWorlds,&QPushButton::clicked,this,&MainWindow::backup);
    connect(d->worldFolder,&QPushButton::clicked,this,[this]{openInstanceFolder("saves");});
    connect(d->openWorld,&QPushButton::clicked,this,[this,d] {
        Target t;
        if (!currentTarget(t) || !d->worlds->currentItem()) return;
        try {openPath(core::worldPath(t.dir,d->worlds->currentItem()->data(Qt::UserRole).toString().toStdString()));}
        catch (const std::exception& e) {error(this,QString::fromUtf8(e.what()));}
    });
    connect(d->playWorld,&QPushButton::clicked,this,[this,d] {
        auto* row=d->worlds->currentItem();
        if (!canStartGame() || !row || row->isHidden()) return;
        const auto name=row->data(Qt::UserRole).toString();
        if (QMessageBox::question(this,"Quick Play",
            local("Запустити «%1» у %2?\nПеред зміною версії зроби копію світу.",
                  "Launch “%1” in %2?\nBack up the world before changing versions.").arg(name,ui->versionBox->currentText()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        ui->navPlay->click();
        launchGame(name);
    });
    connect(d->navWorlds,&QToolButton::clicked,this,&MainWindow::showWorlds);
    connect(d->saves,&QPushButton::clicked,d->navWorlds,&QToolButton::click);
}

void MainWindow::showWorlds() {
    Target t;
    if (!currentTarget(t)) {ui->navPlay->click();return;}
    auto* d=desktop;
    d->worldFilter->clear();
    d->worlds->clear();
    ui->stack->setCurrentIndex(6);
    const QString root=qs(core::u8(t.dir));
    d->worldTitle->setText(local("Світи","Worlds")+"   /   "+qs(t.mc));
    d->worldInfo->setText(local("Шукаю світи…","Scanning saves…"));
    background(this,[root] {
        QList<QPair<QDateTime,QString>> result;
        QDir dir(root+"/saves");
        for (const auto& name:dir.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)) {
            QFileInfo f(dir.filePath(name+"/level.dat"));
            if (f.isFile() && !f.isSymLink()) result.append(qMakePair(f.lastModified(),name));
        }
        std::sort(result.rbegin(),result.rend());
        return result;
    },[this,d,root](const QList<QPair<QDateTime,QString>>& result) {
        Target active;
        if (ui->stack->currentIndex()!=6 || !currentTarget(active) || qs(core::u8(active.dir))!=root) return;
        d->worlds->clear();
        for (const auto& entry:result) {
            auto* item=new QListWidgetItem(QIcon(tile(40)),entry.second+"\n"+entry.first.toString("dd.MM.yyyy   HH:mm"));
            item->setData(Qt::UserRole,entry.second);
            item->setSizeHint({0,64});
            d->worlds->addItem(item);
            item->setHidden(!entry.second.contains(d->worldFilter->text(),Qt::CaseInsensitive));
        }
        d->worldInfo->setText(result.isEmpty()?local("У цій збірці ще немає світів. Створи світ у грі.",
            "No saves yet. Create a world in this instance."):local("Quick Play потребує сумісної версії Minecraft 1.20+.",
            "Quick Play requires a compatible Minecraft 1.20+ version."));
        if (!result.isEmpty()) d->worlds->setCurrentRow(0);
    },[d](QString message){d->worldInfo->setText(message);});
}
