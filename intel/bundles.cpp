#include "bundles.h"
#include "view.h"
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QRegularExpression>

using namespace extras;
namespace bundles {
namespace fs=core::fs;
using core::json;
using core::Loader;
static std::string key(Loader loader) {
    return loader==Loader::Fabric?"fabric-loader":core::loaderSlug(loader);
}
static QString qpath(const fs::path& path) {return qs(core::u8(path));}

static std::string loaderVersion(const Target& source) {
    if (!source.loaderVersion.empty()) return source.loaderVersion;
    auto& mc=source.mc;
    if (source.loader==Loader::Fabric) {
        auto versions=json::parse(core::httpGet("https://meta.fabricmc.net/v2/versions/loader/"+core::urlEncode(mc)));
        for (const auto& row:versions)
            if (row.at("loader").value("stable",false)) return row.at("loader").at("version").get<std::string>();
    } else if (source.loader==Loader::Forge) {
        auto versions=json::parse(core::httpGet("https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json")).at("promos");
        return versions.value(mc+"-recommended",versions.value(mc+"-latest",""));
    } else if (source.loader==Loader::NeoForge) {
        return core::neoVersion(core::httpGet("https://maven.neoforged.net/releases/net/neoforged/neoforge/maven-metadata.xml"),mc);
    }
    return {};
}

// Read only named entries. No archive path is ever extracted by the child process.
static QByteArray zipTool(const QString& cwd,const QString& tool,const QStringList& args,
                          qint64 limit,QIODevice* dest=nullptr) {
    QProcess p;
    p.setWorkingDirectory(cwd);
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start("/usr/bin/"+tool,args,QIODevice::ReadOnly);
    if (!p.waitForStarted(4000)) throw std::runtime_error("Не вдалося запустити ZIP");
    QByteArray content;
    QElapsedTimer elapsed;
    elapsed.start();
    try {
        do {
            core::checkCancel();
            if (elapsed.elapsed()>180000) throw std::runtime_error("Перевищено час роботи з архівом");
            p.waitForReadyRead(60);
            const auto block=p.readAllStandardOutput();
            if ((limit-=block.size())<0) throw std::runtime_error("Завеликий файл у збірці");
            if (!dest) content+=block;
            else if (dest->write(block)!=block.size()) throw std::runtime_error("Помилка запису файлу");
        } while (p.state()!=QProcess::NotRunning);
    } catch (...) {p.kill();p.waitForFinished(1000);throw;}
    if (p.exitStatus()!=QProcess::NormalExit || p.exitCode()!=0)
        throw std::runtime_error("Не вдалося прочитати або створити ZIP");
    return content;
}

void writePack(const Target& source,const QString& name,const QString& output,core::Status& status) {
    QTemporaryDir tmp;
    if (!tmp.isValid() || fs::is_symlink(source.dir)) throw std::runtime_error("Недоступна папка збірки");
    auto stage=fs::u8path(tmp.path().toStdString());
    json deps={{"minecraft",source.mc}};
    if (source.loader!=Loader::Vanilla) {
        auto version=loaderVersion(source);
        if (version.empty()) throw std::runtime_error("Невідома версія завантажувача");
        deps[key(source.loader)]=version;
    }
    json index={{"formatVersion",1},{"game","minecraft"},{"name",name.toStdString()},
                {"versionId","1.0.0"},{"dependencies",deps},{"files",json::array()}};
    fs::create_directory(stage/"overrides");
    std::uintmax_t total=0;
    for (const auto* dir:{"mods","resourcepacks","shaderpacks"}) {
        auto root=source.dir/dir;
        if (!fs::exists(root)) continue;
        if (fs::is_symlink(root)) throw std::runtime_error("Збірка містить символічні посилання");
        for (const auto& entry:fs::directory_iterator(root)) {
            core::checkCancel();
            const auto& path=entry.path();
            if (!fs::is_regular_file(entry.symlink_status()) ||
                (path.extension()!=(std::string(dir)=="mods"?".jar":".zip"))) continue;
            if (entry.file_size()>(512ULL<<20) || (total+=entry.file_size())>(4ULL<<30))
                throw std::runtime_error("Збірка завелика для експорту");
            const auto filename=core::safeRelPath(core::u8(path.filename()));
            status.setText(core::u8(filename));
            fs::create_directories(stage/"overrides"/dir);
            fs::copy_file(path,stage/"overrides"/dir/filename);
        }
    }
    status.progress=.45f;
    core::saveJson(stage/"modrinth.index.json",index);
    zipTool(tmp.path(),"zip",{"-q","-0","-r","bundle.zip","modrinth.index.json","overrides"},1024*1024);
    QFile file(tmp.filePath("bundle.zip"));
    QSaveFile dest(output);
    if (!file.open(QFile::ReadOnly) || !dest.open(QFile::WriteOnly)) throw std::runtime_error("Файл недоступний");
    while (!file.atEnd()) {
        core::checkCancel();
        auto part=file.read(1024*1024);
        if (part.isEmpty() || dest.write(part)!=part.size()) throw std::runtime_error("Збій запису архіву");
        status.progress=.6f+.4f*float(file.pos())/float(file.size());
    }
    if (!dest.commit()) throw std::runtime_error("Не вдалося зберегти архів");
}

static fs::path checkedPath(const std::string& name) {
    auto path=core::safeRelPath(name);
    const auto first=core::u8(*path.begin());
    if (first!="mods" && first!="resourcepacks" && first!="shaderpacks" && first!="config" && name!="options.txt")
        throw std::runtime_error("Непідтримуваний шлях у збірці · "+name);
    return path;
}
std::string readPack(const QString& file,const std::set<std::string>& supported,core::Status& status) {
    QTemporaryDir tmp;
    if (!tmp.isValid()) throw std::runtime_error("Немає тимчасової папки");
    const auto stage=fs::u8path(tmp.path().toStdString());
    const auto archive=QFileInfo(file).absoluteFilePath();
    auto list=zipTool(tmp.path(),"unzip",{"-Z1",archive},4<<20).split('\n');
    if (list.size()>10000 || list.count("modrinth.index.json")!=1) throw std::runtime_error("Некоректний .mrpack");
    auto idx=json::parse(zipTool(tmp.path(),"unzip",{"-p",archive,"modrinth.index.json"},8<<20).toStdString());
    if (idx.value("game","")!="minecraft" || idx.value("formatVersion",0)!=1 || !idx.at("files").is_array()
        || idx.at("files").size()>10000) throw std::runtime_error("Непідтримуваний формат збірки");
    auto deps=idx.at("dependencies");
    auto mc=deps.at("minecraft").get<std::string>();
    if (!supported.count(mc)) throw std::runtime_error("Непідтримувана версія Minecraft · "+mc);
    auto loader=Loader::Vanilla;
    std::string pin;
    for (const auto& dep:deps.items()) {
        if (dep.key()=="minecraft") continue;
        if (loader!=Loader::Vanilla) throw std::runtime_error("У збірці кілька завантажувачів");
        loader=core::parseLoader(dep.key()=="fabric-loader"?"fabric":dep.key());
        pin=dep.value().get<std::string>();
        if (pin.empty() || core::safeName(pin,true)!=pin || pin.find("..")!=std::string::npos)
            throw std::runtime_error("Некоректна версія завантажувача");
    }
    qint64 remaining=4LL<<30;
    int count=0;
    auto progress=[&]{ status.progress=.95f*float(++count)/float(list.size()+idx.at("files").size()); };
    for (const auto& entry:idx.at("files")) {
        core::checkCancel();
        progress();
        if (entry.contains("env") && entry.at("env").value("client","required")=="unsupported") continue;
        auto path=checkedPath(entry.at("path").get<std::string>());
        auto size=entry.at("fileSize").get<qint64>();
        auto hash=entry.at("hashes").at("sha1").get<std::string>();
        if (size<=0 || size>(512LL<<20) || (remaining-=size)<0 || hash.size()!=40 || fs::exists(stage/path))
            throw std::runtime_error("Некоректний файл у збірці");
        status.setText(core::u8(path));
        bool done=false;
        for (const auto& item:entry.at("downloads")) {
            auto link=item.get<std::string>();
            if (core::allowedDownloadUrl(link) && core::downloadFile(link,stage/path,size,hash)) {done=true;break;}
        }
        if (!done) throw std::runtime_error("Не вдалося перевірити "+core::u8(path));
    }
    for (const auto& prefix:{QByteArray("overrides/"),QByteArray("client-overrides/")}) {
        for (const auto& name:list) {
            if (!name.startsWith(prefix) || name.endsWith('/')) continue;
            core::checkCancel();
            auto path=checkedPath(name.mid(prefix.size()).toStdString());
            auto full=stage/path;
            auto member=QString::fromUtf8(name);
            if (member.toUtf8()!=name || member.contains('\r')) throw std::runtime_error("Некоректне ім’я файлу");
            member.replace("[","\\[").replace("*","\\*").replace("?","\\?");
            fs::create_directories(full.parent_path());
            QSaveFile dest(qpath(full));
            if (!dest.open(QFile::WriteOnly)) throw std::runtime_error("Помилка запису");
            zipTool(tmp.path(),"unzip",{"-p",archive,member},qMin<qint64>(512LL<<20,remaining),&dest);
            remaining-=dest.pos();
            if (!dest.commit()) throw std::runtime_error("Помилка розпакування");
            progress();
        }
    }
    core::checkCancel();
    return core::createProfile(idx.value("name","Minecraft"),mc,loader,0,stage,pin);
}
}

void MainWindow::importInstance(bool folder) {
    auto* d=desktop;
    if (locked()) return;
    auto file=folder?QFileDialog::getExistingDirectory(d->center,d->folderImport->text()):
        QFileDialog::getOpenFileName(d->center,"Modrinth",{},"Modrinth (*.mrpack)");
    if (file.isEmpty()) return;
    if (QMessageBox::question(d->center,"Minecraft",
        local("Моди містять виконуваний код. Імпортувати цю збірку з довіреного джерела?",
              "Mods contain executable code. Import this instance from a trusted source?"),
              QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    QStringList versions;
    std::set<std::string> supported;
    {
        std::lock_guard<std::mutex> guard(sh.m);
        for (const auto& v:sh.versions) {versions.append(qs(v.id));supported.insert(v.id);}
    }
    if (folder) {
        auto source=core::fs::u8path(file.toStdString());
        for (const auto* inner:{".minecraft","minecraft"}) if (core::fs::is_directory(source/inner)) {source/=inner;break;}
        if (!core::fs::is_directory(source/"mods") && !core::fs::is_directory(source/"resourcepacks") &&
            !core::fs::is_directory(source/"config") && !core::fs::is_directory(source/"shaderpacks")) {
            error(d->center,local("Вибери папку гри з mods або config.","Choose a game folder containing mods or config."));return;
        }
        bool ok=false;
        auto name=QInputDialog::getText(d->center,"Minecraft",local("Назва збірки","Instance name"),
                           QLineEdit::Normal,QFileInfo(file).fileName(),&ok).trimmed();
        if (!ok || name.isEmpty()) return;
        Target t;
        currentTarget(t);
        auto mc=QInputDialog::getItem(d->center,"Minecraft",local("Версія гри","Game version"),
                             versions,qMax(0,int(versions.indexOf(qs(t.mc)))),false,&ok);
        if (!ok || mc.isEmpty()) return;
        QStringList choices={"Vanilla","Fabric","Forge","NeoForge"};
        auto loader=QInputDialog::getItem(d->center,"Minecraft",local("Завантажувач","Loader"),
                                        choices,int(t.loader),false,&ok);
        if (!ok) return;
        enqueue(name,file,[=](core::Status&){return core::createProfile(name.toStdString(),mc.toStdString(),
            core::Loader(choices.indexOf(loader)),0,source);});
    } else {
        enqueue(QFileInfo(file).fileName(),file,[file,supported](core::Status& status){return bundles::readPack(file,supported,status);});
    }
    d->tools->setCurrentIndex(0);
}

void MainWindow::exportInstance() {
    auto* d=desktop;
    Target t;
    if (locked() || !currentTarget(t)) return;
    QString name=t.isPack?qs(t.packName):"Minecraft "+qs(t.mc);
    if (QMessageBox::question(d->center,"Modrinth",
        local("Архів міститиме активні JAR і ZIP. Поширюй лише файли, на які маєш дозвіл. Створити архів?",
              "This includes active JARs and ZIPs. Only share files you have permission to distribute. Create archive?"),
              QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    auto path=QFileDialog::getSaveFileName(d->center,"Modrinth",QString(name).replace('/','-')+".mrpack","Modrinth (*.mrpack)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".mrpack",Qt::CaseInsensitive)) path+=".mrpack";
    enqueue(local("Експорт · ","Export · ")+name,path,[t,name,path](core::Status& status){
        bundles::writePack(t,name,path,status);return std::string();
    });
    d->tools->setCurrentIndex(0);
}
