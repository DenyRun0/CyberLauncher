#include "view.h"

using namespace extras;
using namespace desktopui;

void MainWindow::enqueue(const QString& name,const QString& key,
                         std::function<std::string(core::Status&)> work) {
    auto* d=desktop;
    for (const auto& job:d->jobs) if (job.key==key) {
        openCenter(0);
        return;
    }
    d->jobs.push_back({name,key,std::move(work)});
    auto* row=new QListWidgetItem(QIcon(glyph(Save,20)),name,d->queue);
    row->setSizeHint({0,46});
    row->setToolTip(name);
    sh.mods.st.setText((local("У черзі · ","Queued · ")+name).toStdString());
    refreshCenter();
}

void MainWindow::queueProject(const core::ModHit& hit,const std::string& kind,const std::string& pin) {
    if (!core::testRoot.empty() || extraBusy || sh.st.busy || sh.st.gameRunning) return;
    const auto id=hit.projectId;
    if (kind=="mod" && (desktop->indexing || desktop->modIndex.projects.count(id))) return;
    auto name=qs(hit.title);
    if (kind=="modpack") {
        auto loader=modpackLoader();
        auto mc=desktop->packBrowser.version->currentData().toString().toStdString();
        enqueue(name+"  ·  "+qs(core::loaderSlug(loader))+" "+qs(mc),qs(id),[id,loader,mc,pin](core::Status& st){
            return core::installModpack(id,st,loader,mc,pin);
        });
        return;
    }
    if (kind=="mod" && currentLoader()==core::Loader::Vanilla) {
        if (currentVersionId().startsWith("pack:")) {
            error(this,local("Вибери збірку з Fabric, Forge або NeoForge.","Choose a Fabric, Forge or NeoForge instance."));
            return;
        }
        if (QMessageBox::question(this,"Fabric",local("Увімкнути Fabric для Minecraft %1 і додати мод?",
            "Enable Fabric for Minecraft %1 and add this mod?").arg(currentVersionId()))!=QMessageBox::Yes) return;
        ui->loaderBox->setCurrentIndex(int(core::Loader::Fabric));
    }
    Target t;
    if (!currentTarget(t)) return;
    enqueue(name+"  ·  "+qs(t.isPack?t.packName:t.mc),qs(id+core::u8(t.dir)),[t,id,kind,pin](core::Status& st){
        const auto dir=t.dir/core::contentFolder(kind);
        if (core::fs::is_symlink(t.dir) || core::fs::is_symlink(dir) || (t.isPack && !core::fs::is_directory(t.dir)))
            throw std::runtime_error("Збірка недоступна");
        if (kind=="mod") {
            core::installMod(id,t.mc,t.loader,dir,st,pin);
        } else core::installExtra(id,t.mc,dir);
        return std::string();
    });
}

void MainWindow::refreshCenter() {
    auto* d=desktop;
    bool game=sh.st.busy;
    if (d->wasBusy && !game)
        postNotice(sh.st.gameRunning?local("Minecraft запущено","Minecraft started"):ui->statusLabel->text(),!sh.st.gameRunning);
    if (game && !d->wasBusy) {d->lastBytes=0;d->speedClock.start();d->speed=0;}
    d->wasBusy=game;
    if (!d->jobs.empty() && !d->hold && !d->meter && !locked()) {
        auto job=d->jobs.front();
        transferring=true;
        d->meter=std::make_shared<core::TransferMeter>();
        d->transferStatus=std::make_shared<core::Status>();
        d->speedClock.start();d->lastBytes=0;d->speed=0;
        auto finish=[this,d,job](const QString& fail,const std::string& slug){
            QString result=fail.isEmpty()?local("Готово · ","Complete · ")+job.name:job.name+" · "+fail;
            d->lastJob=result;
            postNotice(result,!fail.isEmpty());
            d->jobs.pop_front();
            delete d->queue->takeItem(0);
            sh.mods.st.setText(result.toStdString());
            sh.packs.st.setText(result.toStdString());
            if (!slug.empty()) {
                std::lock_guard<std::mutex> lk(sh.pm);
                sh.newPack=slug;
                sh.profilesDirty=true;
            }
            sh.installedDirty=true;
            d->meter.reset();
            d->transferStatus.reset();
            transferring=false;
            if (d->jobs.empty()) d->hold=false;
        };
        background(this,[job,m=d->meter,s=d->transferStatus]{
            core::MeterScope meter(*m);
            core::checkCancel();
            return job.work(*s);
        },[finish](const std::string& slug){finish({},slug);},[finish](QString error){finish(error,{});});
    }
    const auto count=d->jobs.size();
    const bool active=game || d->meter;
    const bool paused=game?core::pauseLaunch.load():d->hold;
    d->tasks->setText(game?local("Запуск","Launching"):count?local("Черга · %1","Queue · %1").arg(qulonglong(count)):
                      local("Завантаження","Downloads"));
    if (d->unread && d->center->isVisible() && d->tools->currentIndex()==4) d->unread=0;
    if (d->bell->property("unread").toBool()!=bool(d->unread)) {
        d->bell->setProperty("unread",bool(d->unread));
        d->bell->setIcon(QIcon(glyph(Bell,19,d->unread?QColor("#42ed98"):QColor("#dde8f4"))));
    }
    d->bell->setToolTip(local("Сповіщення · %1","Notifications · %1").arg(d->unread));
    const auto bytes=game?core::launchBytes.load():d->meter?d->meter->bytes.load():0;
    if (active && d->speedClock.elapsed()>=500) {
        d->speed=double(bytes-d->lastBytes)*1000.0/d->speedClock.restart()/1048576.;
        d->lastBytes=bytes;
    }
    if (!d->center->isVisible()) return;
    QString info;
    if (d->transferStatus) {
        std::lock_guard<std::mutex> guard(d->transferStatus->m);
        info=qs(d->transferStatus->text);
    }
    const auto label=game?ui->statusLabel->text():count?d->jobs.front().name:
        d->lastJob.isEmpty()?local("Черга порожня","Queue is empty"):d->lastJob;
    elideLabel(d->transferTitle,label);
    float progress=game?sh.st.progress.load():d->transferStatus?d->transferStatus->progress.load():0;
    if (!game && progress==0 && d->meter && d->meter->expected>0)
        progress=float(d->meter->received.load())/d->meter->expected.load();
    d->transferProgress->setRange(0,active && progress==0 && !paused?0:1000);
    d->transferProgress->setValue(int(std::clamp(progress,0.f,1.f)*1000));
    d->rate->setText(paused?local("Призупинено","Paused"):active?
        local("%1 МБ/с    ·    %2 МБ    ·    %3%    %4","%1 MB/s    ·    %2 MB    ·    %3%    %4")
          .arg(d->speed,0,'f',2).arg(bytes/1048576.,0,'f',1).arg(int(progress*100)).arg(info.left(45)):
          local("Можна закрити це вікно. Черга працює у фоні.","Close this panel to keep downloading in the background."));
    d->pauseQueue->setText(paused?local("Продовжити","Resume"):local("Пауза","Pause"));
    d->pauseQueue->setEnabled(active || count);
    d->stopTransfer->setEnabled(active);
    d->clearQueue->setEnabled(count>(d->meter?1u:0u));
    d->scan->setEnabled(!locked() && currentLoader()!=core::Loader::Vanilla);
    d->updateAll->setEnabled(!locked() && !d->report.changes.empty() && d->reviewKey==modsContext);
    for (auto* b:{d->folderImport,d->packImport,d->packExport}) b->setEnabled(!locked() && sh.state==1);
    d->sharingHint->setText(local("Активна збірка · ","Active instance · ")+ui->versionBox->currentText()+
                            "  /  "+qs(core::loaderSlug(currentLoader())));
}

void MainWindow::runPreflight(const QString& world,const QString& server) {
    Target t;
    if (!currentTarget(t)) return;
    const auto id=currentVersionId();
    extraBusy=true;
    sh.st.setText(local("Перевіряю сумісність модів…","Checking mod compatibility…").toStdString());
    auto done=[this,t,id,world,server](QString problems) {
        extraBusy=false;
        sh.st.setText({});
        if (id!=currentVersionId() || currentLoader()!=t.loader) return;
        if (!problems.isEmpty()) {
            postNotice(problems,true);
            QMessageBox box(QMessageBox::Warning,local("Сумісність модів","Mod compatibility"),
                local("Є зауваження до збірки. Продовжити запуск?","There are warnings. Launch anyway?"),
                QMessageBox::Yes|QMessageBox::No,this);
            box.setTextFormat(Qt::PlainText);
            box.setInformativeText(problems.left(450));
            box.setDetailedText(problems);
            box.setDefaultButton(QMessageBox::No);
            auto* repair=box.addButton("CyberFix",QMessageBox::ActionRole);
            int result=box.exec();
            if (box.clickedButton()==repair) {cyberFix();return;}
            if (result!=QMessageBox::Yes) return;
        }
        launchGame(world,server,true);
    };
    background(this,[t]{return qs(core::preflightMods(t.dir/"mods",t.mc,t.loader));},done,
        [done](QString reason){done(local("Перевірку не завершено. ","Check incomplete. ")+reason);});
}

void MainWindow::scanUpdates() {
    auto* d=desktop;
    if (locked()) {
        d->updateText->setText(local("Дочекайся завершення завдань і повтори перевірку.",
                                     "Finish pending tasks, then check again."));
        return;
    }
    Target t;
    d->report={};
    d->updates->clear();
    if (!currentTarget(t) || t.loader==core::Loader::Vanilla) {
        d->updateText->setText(local("Вибери збірку з модами на головній.","Select a modded instance on Home."));
        return;
    }
    d->reviewKey=modsContext;
    extraBusy=true;
    d->updateText->setText(local("Шукаю оновлення на Modrinth…","Checking Modrinth for updates…"));
    background(this,[t]{return core::reviewMods(t.dir/"mods",t.mc,t.loader);},[this,d](core::ModReview report){
        extraBusy=false;
        if (d->reviewKey!=modsContext) {d->updateText->setText(local("Збірка змінилася","Instance changed"));return;}
        d->report=std::move(report);
        auto text=local("Розпізнано %1 із %2    ·    Оновлень %3","Recognized %1 of %2    ·    Updates %3")
            .arg(qulonglong(d->report.known)).arg(qulonglong(d->report.total)).arg(qulonglong(d->report.changes.size()));
        d->updateText->setText(text);
        if (!d->report.issues.empty()) {
            auto* issue=new QListWidgetItem(qs(d->report.issues),d->updates);
            issue->setForeground(QColor("#ffbd7a"));
        }
        for (const auto& c:d->report.changes) {
            const auto name=qs(core::u8(c.oldFile.filename()));
            auto* row=new QListWidgetItem(projectAvatar(name),name+"\n→  "+qs(core::u8(c.newFile.filename())),d->updates);
            row->setSizeHint({0,62});
        }
        postNotice(text);
    },[this,d](QString msg){extraBusy=false;d->updateText->setText(msg.left(150));postNotice(msg,true);});
}

void MainWindow::cyberFix() {
    Target t;
    if (locked() || !currentTarget(t)) return;
    const auto id=currentVersionId();
    extraBusy=true;
    desktop->fix->setText("CyberFix …");
    auto finish=[this] {
        extraBusy=false;
        desktop->fix->setText("CyberFix");
    };
    background(this,[t]{
        if (t.loader==core::Loader::Vanilla) return core::InstallPlan{};
        return core::inspectMods(t.dir/"mods",t.mc,t.loader);
    },[this,id,t,finish](const core::InstallPlan& plan){
        finish();
        if (currentVersionId()!=id || currentLoader()!=t.loader) return;
        auto* dialog=new QDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle("CyberFix");
        dialog->setObjectName("cyberFixReport");
        dialog->resize(570,390);
        auto* body=new QVBoxLayout(dialog);
        body->setContentsMargins(24,20,24,20);
        body->setSpacing(14);
        body->addWidget(caption("sectionHeading","CyberFix   /   "+qs(t.mc)+"  ·  "+qs(core::loaderSlug(t.loader))));
        auto count=plan.additions.size();
        auto* info=caption("detail",t.loader==core::Loader::Vanilla?
            local("Vanilla не завантажує моди. Для перевірки вибери збірку з модами.",
                  "Vanilla does not load mods. Select a modded instance to check dependencies."):
            local("Розпізнано %1 із %2 активних модів. Бракує залежностей — %3.",
                  "Recognized %1 of %2 active mods. Missing dependencies — %3.")
            .arg(qulonglong(plan.known)).arg(qulonglong(plan.before.size())).arg(qulonglong(count)));
        info->setWordWrap(true);
        body->addWidget(info);
        auto* files=new QListWidget;
        for (const auto& v:plan.additions)
            files->addItem("＋  "+qs(core::primaryFile(v).at("filename").get<std::string>()));
        if (!count && t.loader!=core::Loader::Vanilla)
            files->addItem(local("Для розпізнаних модів нічого додавати не потрібно.","No additions needed for recognized mods."));
        const auto log=core::logTail(core::rootDir()/"game.log");
        if (!log.empty()) {
            files->addItem(local("Останній журнал гри (усі збірки)","Last game log (all instances)"));
            files->addItem(qs(core::advice(core::classify(log),i18n::lang()==i18n::Lang::En)));
        }
        if (!files->count()) {files->hide();dialog->resize(570,188);}
        files->setWordWrap(true);
        body->addWidget(files,1);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close);
        buttons->button(QDialogButtonBox::Close)->setText(local("Закрити","Close"));
        auto* open=buttons->addButton(local("Журнал","Log"),QDialogButtonBox::ActionRole);
        connect(open,&QPushButton::clicked,dialog,[this,dialog]{dialog->reject();ui->navLog->click();});
        if (count) {
            auto* install=buttons->addButton(local("Додати залежності","Install dependencies"),QDialogButtonBox::AcceptRole);
            install->setObjectName("primaryAction");
            connect(install,&QPushButton::clicked,dialog,[this,dialog,plan,t,id]{
                dialog->accept();
                if (locked() || id!=currentVersionId() || currentLoader()!=t.loader) return;
                enqueue("CyberFix · "+qs(t.mc),"fix/"+id,[plan,t](core::Status& status){
                    if (!core::fs::is_directory(t.dir)) throw std::runtime_error("Збірка недоступна");
                    core::applyPlan(plan,t.dir/"mods",status);
                    return std::string();
                });
                openCenter(0);
            });
        }
        connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
        body->addWidget(buttons);
        dialog->open();
    },[this,finish](QString reason) {
        finish();
        postNotice("CyberFix · "+reason,true);
        QMessageBox box(QMessageBox::Warning,"CyberFix",reason,QMessageBox::Close,this);
        box.setTextFormat(Qt::PlainText);
        auto* manage=box.addButton(local("Керувати модами","Manage mods"),QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton()==manage) openLibrary(0,false);
    });
}
