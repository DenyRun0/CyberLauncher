#include "view.h"
#include <QSaveFile>
#include <QSet>
#include <QSpinBox>
#include <QFileInfo>
#include <QTableWidget>
#include <QHeaderView>

using namespace desktopui;
using namespace extras;

void MainWindow::showHistory() {
    Target t;
    if (locked() || !currentTarget(t)) return;
    const auto dir=t.dir/"mods";
    core::json log;
    try {core::checkModDirectory(dir);log=core::modHistory(dir);}
    catch (const std::exception& e) {error(this,QString::fromUtf8(e.what()));return;}
    QDialog dialog(this);
    dialog.setWindowTitle(local("Історія модів","Mod history"));
    dialog.resize(720,470);
    auto* body=new QVBoxLayout(&dialog);
    body->addWidget(caption("sectionHeading",dialog.windowTitle()+"  ·  "+ui->versionBox->currentText()));
    auto* list=new QListWidget;
    body->addWidget(list,1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Close)->setText(local("Закрити","Close"));
    auto* restore=buttons->addButton(local("Повернути версію","Roll back version"),QDialogButtonBox::AcceptRole);
    auto* files=buttons->addButton(local("Архіви","Backups"),QDialogButtonBox::ActionRole);
    connect(files,&QPushButton::clicked,desktop->archives,&QPushButton::click);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(restore,&QPushButton::clicked,&dialog,&QDialog::accept);
    restore->setEnabled(false);
    body->addWidget(buttons);
    const QMap<QString,QString> labels={{"install",local("Встановлено","Installed")},
        {"archive",local("В архіві","Archived")},{"import",local("Імпорт","Import")},
        {"update",local("Оновлено","Updated")},{"restore",local("Відновлено","Restored")}};
    for (int i=int(log.size())-1;i>=0;--i) {
        const auto& item=log.at(i);
        if (!item.is_object() || !item.contains("time") || !item.at("time").is_number_integer()) continue;
        auto action=qs(core::dependencyId(item,"action"));
        auto date=QDateTime::fromSecsSinceEpoch(item.at("time").get<qint64>()).toString("dd.MM.yyyy  HH:mm");
        auto* row=new QListWidgetItem(date+"    ·    "+labels.value(action)+"    ·    "+qs(core::dependencyId(item,"name")),list);
        row->setData(Qt::UserRole,i);
        row->setData(Qt::UserRole+1,action=="update");
        row->setToolTip(qs(core::dependencyId(item,"previous")));
    }
    connect(list,&QListWidget::currentItemChanged,&dialog,[restore](QListWidgetItem* row){
        restore->setEnabled(row && row->data(Qt::UserRole+1).toBool());
    });
    if (!list->count()) list->addItem(local("Тут з’являться нові зміни модів цієї збірки.","New mod changes in this instance will appear here."));
    if (!dialog.exec() || !list->currentItem() || locked()) return;
    auto entry=log.at(list->currentItem()->data(Qt::UserRole).toInt());
    if (QMessageBox::question(this,"CyberLauncher",local("Зберегти поточний файл в архіві й повернути %1?",
        "Archive the current file and restore %1?").arg(qs(core::dependencyId(entry,"previous"))),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    Target active;
    if (locked() || !currentTarget(active) || active.dir!=t.dir) return;
    extraBusy=true;
    background(this,[dir,entry]{
        core::restoreMod(dir,entry,core::uniqueBackup(core::rootDir(),"rollback"));
        return true;
    },[this](bool){
        extraBusy=false;sh.installedDirty=true;reloadInstance();
        postNotice(local("Попередню версію мода відновлено","Previous mod version restored"));
    },[this](QString why){extraBusy=false;error(this,why);});
}

void MainWindow::comparePacks() {
    auto profiles=core::listProfiles();
    if (profiles.size()<2) {
        QMessageBox::information(this,"CyberLauncher",local("Додай щонайменше дві збірки для порівняння.",
            "Add at least two instances to compare them."));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(local("Порівняння збірок","Compare instances"));
    dialog.resize(800,520);
    auto* body=new QVBoxLayout(&dialog);
    auto* row=new QHBoxLayout;
    auto* a=new QComboBox;
    auto* b=new QComboBox;
    int selected=0;
    for (const auto& profile:profiles) {
        if (currentVersionId()=="pack:"+qs(profile.slug)) selected=a->count();
        for (auto* box:{a,b}) {
            box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            box->addItem(qs(profile.name));
        }
    }
    a->setCurrentIndex(selected);
    b->setCurrentIndex(selected==0?1:0);
    row->addWidget(a,1);row->addWidget(b,1);body->addLayout(row);
    auto* info=caption("detail");
    body->addWidget(info);
    auto* table=new QTableWidget(0,2);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    body->addWidget(table,1);
    auto refresh=[&]{
        const auto& left=profiles.at(a->currentIndex());
        const auto& right=profiles.at(b->currentIndex());
        auto desc=[this](const core::Profile& p){
            return qs(p.mcVersion+" · "+core::loaderSlug(p.loader))+"  ·  "+
                QString::number(p.ramGb?p.ramGb:ui->ramSpin->value())+local(" ГБ"," GB");
        };
        table->setHorizontalHeaderLabels({desc(left),desc(right)});
        auto files=[](const core::Profile& p) {
            return QDir(qs(core::u8(p.dir/"mods"))).entryList({"*.jar"},QDir::Files|QDir::NoSymLinks,QDir::Name);
        };
        auto x=files(left),y=files(right);
        QSet<QString> l(x.begin(),x.end()),r(y.begin(),y.end());
        const int common=(l&r).size();
        auto first=(l-r).values(),second=(r-l).values();
        std::sort(first.begin(),first.end());std::sort(second.begin(),second.end());
        info->setText(local("Активні JAR за назвою · спільних %1 · лише зліва %2 · лише справа %3",
              "Active JAR filenames · shared %1 · left only %2 · right only %3").arg(common).arg(first.size()).arg(second.size()));
        table->clearContents();
        table->setRowCount(qMax(first.size(),second.size()));
        for (int i=0;i<table->rowCount();++i) {
            table->setItem(i,0,new QTableWidgetItem(first.value(i)));
            table->setItem(i,1,new QTableWidgetItem(second.value(i)));
        }
    };
    for (auto* box:{a,b}) connect(box,&QComboBox::currentIndexChanged,&dialog,refresh);
    refresh();dialog.exec();
}

// Edit only the selected keys of the instance's own options.txt, retaining
// unrelated settings and a byte-for-byte backup of the previous file.
void MainWindow::graphicsOptions() {
    Target t;
    if (locked() || !currentTarget(t) || !t.isPack) return;
    auto file=qs(core::u8(t.dir/"options.txt"));
    auto read=[&](QByteArray& data){
        QFileInfo info(file);
        if (info.isSymLink() || QFileInfo(qs(core::u8(t.dir))).isSymLink() || !QDir(qs(core::u8(t.dir))).exists()) return false;
        if (!info.exists()) return true;
        QFile source(file);
        if (!info.isFile() || source.size()>1024*1024 || !source.open(QIODevice::ReadOnly)) return false;
        data=source.readAll();
        return source.error()==QFileDevice::NoError;
    };
    QByteArray original;
    if (!read(original)) {error(this,file);return;}
    QDialog dialog(this);
    dialog.setWindowTitle(local("Графіка · ","Graphics · ")+qs(t.packName));
    dialog.setMinimumWidth(440);
    auto* form=new QFormLayout(&dialog);
    auto lines=original.split('\n');
    auto value=[&](QByteArray key){
        for (auto& line:lines) if (line.startsWith(key+":")) return line.mid(key.size()+1).trimmed();
        return QByteArray();
    };
    auto* distance=new QSpinBox;
    distance->setRange(2,32);
    auto* fps=new QSpinBox;
    fps->setRange(10,260);fps->setSingleStep(10);
    auto* sync=new QCheckBox("VSync");
    distance->setValue(value("renderDistance").isEmpty()?12:value("renderDistance").toInt());
    fps->setValue(value("maxFps").isEmpty()?120:value("maxFps").toInt());
    sync->setChecked(value("enableVsync")!="false");
    form->addRow(local("Дальність промальовування","Render distance"),distance);
    form->addRow(local("Ліміт FPS","FPS limit"),fps);
    form->addRow(sync);
    auto* note=caption("detail",local("Параметри записуються в options.txt цієї збірки. Попередній файл залишиться в архіві.",
        "Writes to this instance’s options.txt. The previous file stays in backups."));
    note->setWordWrap(true);form->addRow(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!dialog.exec() || locked()) return;
    QByteArray latest;
    if (!read(latest) || latest!=original) {error(this,local("Файл змінився","File changed"));return;}
    if (QFile::exists(file)) try {
        auto backup=core::uniqueBackup(core::rootDir(),"graphics");
        core::fs::copy_file(t.dir/"options.txt",backup/"options.txt");
    } catch (const std::exception& e) {error(this,QString::fromUtf8(e.what()));return;}
    auto put=[&](QByteArray key,QByteArray next) {
        bool found=false;
        for (auto& line:lines) if (line.startsWith(key+":")) {line=key+":"+next;found=true;}
        if (!found) lines.append(key+":"+next);
    };
    put("renderDistance",QByteArray::number(distance->value()));
    put("maxFps",QByteArray::number(fps->value()));
    put("enableVsync",sync->isChecked()?"true":"false");
    QByteArray result;
    for (auto& line:lines) if (!line.isEmpty()) result+=line+"\n";
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(result)!=result.size() || !out.commit()) error(this,out.errorString());
    else postNotice(local("Налаштування графіки збережено","Graphics settings saved"));
}

void MainWindow::installSelection() {
    if (locked() || contentType()!="mod") return;
    std::vector<core::ModHit> hits;
    {
        std::lock_guard<std::mutex> guard(sh.mods.m);
        hits=sh.mods.hits;
    }
    if (hits.empty()) return;
    QDialog dialog(this);
    dialog.resize(520,500);
    dialog.setWindowTitle(desktop->batch->text());
    auto* layout=new QVBoxLayout(&dialog);
    layout->addWidget(caption("sectionHeading",ui->versionBox->currentText()));
    auto* list=new QListWidget;
    layout->addWidget(list,1);
    for (auto& h:hits) {
        auto* item=new QListWidgetItem(qs(h.title)+"   ·   "+qs(h.author),list);
        if (desktop->modIndex.projects.count(h.projectId)) {
            item->setText(item->text()+local(" · Встановлено"," · Installed"));
            item->setFlags(Qt::NoItemFlags);
        } else item->setCheckState(Qt::Unchecked);
    }
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* install=buttons->addButton(local("Встановити","Install"),QDialogButtonBox::AcceptRole);
    install->setObjectName("primaryAction");
    install->setEnabled(false);
    connect(list,&QListWidget::itemChanged,&dialog,[list,install]{
        int n=0;
        for (int i=0;i<list->count();++i) if (list->item(i)->checkState()==Qt::Checked) ++n;
        install->setEnabled(n>0);
        install->setText(local("Встановити · ","Install · ")+QString::number(n));
    });
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(buttons);
    if (!dialog.exec() || locked()) return;
    if (currentLoader()==core::Loader::Vanilla) {
        if (currentVersionId().startsWith("pack:")) {
            error(this,local("Вибери збірку з модами.","Select a modded instance."));return;
        }
        if (QMessageBox::question(this,"Fabric",local("Увімкнути Fabric?","Enable Fabric?"))!=QMessageBox::Yes) return;
        ui->loaderBox->setCurrentIndex(int(core::Loader::Fabric));
    }
    Target t;
    if (!currentTarget(t)) return;
    std::vector<std::string> ids;
    for (int i=0;i<list->count();++i)
        if (list->item(i)->checkState()==Qt::Checked) ids.push_back(hits.at(i).projectId);
    if (ids.empty()) return;
    auto root=ids.back();ids.pop_back();
    enqueue(local("Моди · ","Mods · ")+QString::number(qulonglong(ids.size()+1)),
        "batch/"+currentVersionId(),[t,root,ids](core::Status& status){
            if (t.isPack && !core::fs::is_directory(t.dir)) throw std::runtime_error("Збірка недоступна");
            auto dir=t.dir/"mods";
            auto plan=core::inspectMods(dir,t.mc,t.loader,root,{},ids);
            core::applyPlan(plan,dir,status);
            return std::string();
        });
    openCenter(0);
}
