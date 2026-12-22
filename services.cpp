#include "updates.hpp"
#include "extras.h"
#include <QTemporaryDir>
#include <QDateTime>
#include <QClipboard>
#include <QColorDialog>
#include <QCryptographicHash>
#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QTcpSocket>
#ifdef CYBER_INTEL_UI
#include "intel/view.h"
#include <QTcpServer>
#include <QDebug>
#endif
#include <QImageReader>
#include <QBuffer>
#include <QRandomGenerator>
#include <QVersionNumber>
#include <QTimer>
#include <QTextDocument>
using namespace extras;

void MainWindow::setAccent(const QString& value) {
    QColor color(value);
    if (!color.isValid()) return;
    accent=color.name();
    auto theme=baseStyle;
#ifdef CYBER_INTEL_UI
    setProperty("scheme",themeIndex);
    if (themeIndex==1) {
        QFile file(":/intel/light.qss");
        if (file.open(QIODevice::ReadOnly)) theme+=QString::fromUtf8(file.readAll());
    } else if (themeIndex==2) {
        theme.replace("#0e131c","#000000").replace("#171c21","#000000").replace("#262d33","#0b0b0b")
            .replace("#19222d","#090909").replace("rgba(9,14,23,237)","#000000")
            .replace("rgba(13,21,35,224)","#050505").replace("#243042","#171717");
    } else if (themeIndex==3) {
        theme.replace("#0e131c","#11241d").replace("#171c21","#14251c").replace("#262d33","#233c2c")
            .replace("#19222d","#1b3225").replace("rgba(9,14,23,237)","#13291e")
            .replace("rgba(13,21,35,224)","#182f22").replace("#243042","#304834")
            .replace("#374558","#4b6b49");
        theme.replace(QRegularExpression("border-radius: [0-9]+px"),"border-radius: 2px");
        theme+="QPushButton#playButton { border-bottom: 5px solid #265727; font-family: Menlo; }";
    }
    auto ink=(color.red()*299+color.green()*587+color.blue()*114)>143000?"#08150e":"#ffffff";
    theme.replace("#25dc7a",accent).replace("#062218",ink).replace("#42ef93",color.lighter(118).name());
    theme.replace("#1bd96a",accent).replace("#4ae78d",color.lighter(118).name())
        .replace("#03150a",ink).replace("#092819",ink).replace("#64dabe",accent);
    ui->playButton->setIcon(QIcon(artwork::glyph(artwork::Play,22,QColor(ink))));
    desktop->options->setIcon(QIcon(artwork::glyph(artwork::Down,18,QColor(ink))));
#endif
    theme.replace("#22d65f",accent).replace("#3ee878",color.lighter(118).name());
    theme.replace("#03150a",color.lightnessF()<.5?"#ffffff":"#08150e");
    setStyleSheet(theme);
}

void MainWindow::showServices() {
    QDialog dialog(this);
    dialog.setWindowTitle(settingsBtn->text());
    dialog.setMinimumWidth(480);
    auto* layout=new QFormLayout(&dialog);
    auto* ms=new QLineEdit(clientId);
    auto* discord=new QLineEdit(discordId);
    auto* automatic=new QCheckBox(local("Перевіряти нові версії під час запуску","Check for updates on startup"));
    automatic->setChecked(checkUpdates);
    auto* updateMods=new QCheckBox(local("Автооновлення модів останнього профілю при запуску","Auto-update mods of last profile on startup"));
    updateMods->setChecked(autoMods);
    layout->addRow("Microsoft Client ID",ms);
    layout->addRow("Discord Application ID",discord);
    auto* note=new QLabel(local("Лише публічні ID. Порожнє поле Discord вимикає показ гри.",
                                "Public IDs only. Leave Discord blank to turn off activity sharing."));
    note->setWordWrap(true);
    layout->addRow(note);
    layout->addRow(automatic);
    auto* install=new QCheckBox(local("Автоматично встановлювати перевірені релізи","Automatically install verified releases"));
    install->setChecked(autoInstall);
    install->setEnabled(checkUpdates);
    connect(automatic,&QCheckBox::toggled,install,&QCheckBox::setEnabled);
    layout->addRow(install);
    layout->addRow(updateMods);
#ifndef CYBER_INTEL_UI
    auto color=accent, wallpaper=backgroundPath;
    auto* choose=new QPushButton(local("Колір кнопок","Button color"));
    auto* bg=new QPushButton(local("Вибрати фон","Select background"));
    auto* reset=new QPushButton(local("Стандартний вигляд","Reset appearance"));
    auto* files=new QPushButton(local("Відкрити архіви","Open backups"));
    layout->addRow(choose,bg);
    layout->addRow(reset,files);
    connect(files,&QPushButton::clicked,&dialog,[]{
        auto p=core::rootDir()/"backups";
        std::error_code ec; core::fs::create_directories(p,ec);
        if (!ec) openPath(p);
    });
    connect(choose,&QPushButton::clicked,&dialog,[&]{
        auto c=QColorDialog::getColor(QColor(color),&dialog);
        if (c.isValid()) { color=c.name(); choose->setText(color); }
    });
    connect(bg,&QPushButton::clicked,&dialog,[&]{
        auto path=QFileDialog::getOpenFileName(&dialog,"",{},"Images (*.jpg *.jpeg *.png)");
        if (!path.isEmpty()) {wallpaper=path; bg->setText(QFileInfo(path).fileName().left(24));}
    });
    connect(reset,&QPushButton::clicked,&dialog,[&]{
        color="#22d65f"; wallpaper.clear(); choose->setText(color); bg->setText("CyberLauncher");
    });
#endif
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addRow(buttons);
    if (!dialog.exec()) return;
    if (!discord->text().isEmpty() && !QRegularExpression("^[0-9]{15,22}$").match(discord->text().trimmed()).hasMatch()) {
        error(this,"Discord Application ID"); return;
    }
    if (clientId!=ms->text().trimmed()) {
        clientId=ms->text().trimmed(); account={}; ui->nickEdit->setReadOnly(false);
    }
    checkUpdates=automatic->isChecked();
    autoInstall=checkUpdates && install->isChecked();
    autoMods=updateMods->isChecked();
    discordId=discord->text().trimmed();
#ifndef CYBER_INTEL_UI
    setAccent(color);
    QPixmap pix(wallpaper.isEmpty()?":/bg.jpg":wallpaper);
    if (!pix.isNull()) { backgroundPath=wallpaper; bgSource=pix; rebuildBackground(); update(); }
#endif
    translateExtras();
    saveConfig();
}

void MainWindow::signIn() {
    if (locked()) return;
    if (!account.name.empty()) {
        account={};
        ui->nickEdit->setReadOnly(false);
        translateExtras();
        return;
    }
    if (clientId.isEmpty()) showServices();
    if (clientId.isEmpty()) return;
    extraBusy=true;
    const auto client=clientId.toStdString();
    auto failed=[this](QString msg){
        extraBusy=false;
        loginCancel.reset();
        error(this,msg);
    };
    loginBtn->setText("Microsoft…");
    background(this,[client]{return core::requestDevice(client);},[this,client](const core::json& device){
        auto code=qs(device.at("user_code").get<std::string>());
        auto cancel=std::make_shared<std::atomic<bool>>(false);
        loginCancel=cancel;
        auto* box=new QMessageBox(QMessageBox::Information,"Microsoft",
            local("Відкрий microsoft.com/link у браузері й введи код лише для свого входу.\n\n",
                  "Open microsoft.com/link and enter this code only for your own sign-in.\n\n")+code,
                  QMessageBox::Cancel,this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setTextFormat(Qt::PlainText);
        box->setTextInteractionFlags(Qt::TextSelectableByMouse);
        connect(box,&QDialog::finished,this,[cancel]{*cancel=true;});
        QPointer<QMessageBox> guard(box);
        box->open();
        QDesktopServices::openUrl(QUrl("https://www.microsoft.com/link"));
        background(this,[client,device,cancel]{ return core::finishLogin(client,device,*cancel); },
            [this,cancel,guard](const core::Account& user){
                extraBusy=false;
                loginCancel.reset();
                if (!*cancel) {
                    account=user;
                    ui->nickEdit->setText(qs(account.name));
                    ui->nickEdit->setReadOnly(true);
                }
                if (guard) guard->close();
                translateExtras();
            },[this,cancel,guard](QString msg){
                extraBusy=false;
                loginCancel.reset();
                const bool cancelled=*cancel;
                if (guard) guard->close();
                translateExtras();
                if (!cancelled) error(this,msg);
            });
    },[this,failed](QString msg){ translateExtras(); failed(msg); });
}

static core::fs::path installRelease(const core::fs::path& zip,const std::string& digest) {
    namespace fs=core::fs;
    auto exe=fs::u8path(QCoreApplication::applicationFilePath().toStdString());
    fs::path root=exe.parent_path();
#ifdef Q_OS_MACOS
    if (root.filename()!="MacOS" || root.parent_path().filename()!="Contents" ||
        root.parent_path().parent_path().filename()!="CyberLauncher.app") throw std::runtime_error("CyberLauncher.app");
    root=root.parent_path().parent_path().parent_path();
#endif
    QTemporaryDir scratch(qs(core::u8(root/".cyber-update-XXXXXX")));
    if (!scratch.isValid()) throw std::runtime_error("No write access · "+core::u8(root));
    auto target=fs::u8path(scratch.path().toStdString());
    auto archive=target/"release.zip";
    fs::copy_file(zip,archive);
    QFile input(qs(core::u8(archive)));
    QCryptographicHash check(QCryptographicHash::Sha256);
    if (!input.open(QIODevice::ReadOnly) || !check.addData(&input) || check.result().toHex().toStdString()!=digest)
        throw std::runtime_error("SHA-256 mismatch");
    input.close();
    auto stage=target/"files";
    fs::create_directory(stage);
    std::vector<fs::path> files;
#if defined(Q_OS_WIN)
    const auto tar=qEnvironmentVariable("SystemRoot")+"/System32/tar.exe";
    if (core::runCommand({tar.toStdString(),"-xf",core::u8(archive),"-C",core::u8(stage)})!=0 ||
        !fs::is_regular_file(stage/"CyberLauncher.exe")) throw std::runtime_error("Invalid Windows archive");
    for (const auto& f:fs::recursive_directory_iterator(stage)) {
        if (f.is_symlink()) throw std::runtime_error("Invalid Windows package");
        if (!f.is_regular_file()) continue;
        auto rel=f.path().lexically_relative(stage);
        if (!core::windowsBundleFile(rel)) throw std::runtime_error("Manual install · "+core::u8(rel));
        if (rel!="CyberLauncher.exe") files.push_back(rel);
    }
    files.emplace_back("CyberLauncher.exe");
#elif defined(Q_OS_MACOS)
    auto app=stage/"CyberLauncher.app";
    if (core::runCommand({"/usr/bin/ditto","-x","-k",core::u8(archive),core::u8(stage)})!=0 ||
        !fs::is_regular_file(app/"Contents"/"MacOS"/"CyberLauncher") ||
        core::runCommand({"/usr/bin/codesign","--verify","--deep","--strict",core::u8(app)})!=0)
        throw std::runtime_error("Invalid macOS package");
    files.emplace_back("CyberLauncher.app");
#else
    if (exe.filename()!="CyberLauncher" ||
        core::runCommand({"/usr/bin/unzip","-q",core::u8(archive),"CyberLauncher","-d",core::u8(stage)})!=0 ||
        !fs::is_regular_file(stage/"CyberLauncher") || fs::is_symlink(stage/"CyberLauncher"))
        throw std::runtime_error("Invalid Linux archive");
    fs::permissions(stage/"CyberLauncher",fs::perms::owner_exec,fs::perm_options::add);
    files.emplace_back("CyberLauncher");
#endif
    const auto backup=root/(".cyber-previous-"+std::to_string(QDateTime::currentMSecsSinceEpoch()));
    core::installBundle(stage,root,backup,files);
    return backup;
}

void MainWindow::checkRelease(bool silent) {
    if (!updateBtn->isEnabled() || (!silent && locked())) return;
    updateBtn->setEnabled(false);
    auto fail=[this,silent](QString msg){ updateBtn->setEnabled(true); if (!silent) error(this,msg); };
    background(this,[]{
        return core::json::parse(core::httpGet("https://api.github.com/repos/DenyRun0/CyberLauncher/releases/latest"));
    },[this,silent](const core::json& release){
        updateBtn->setEnabled(true);
        auto tag=qs(release.at("tag_name").get<std::string>());
        auto latest=QVersionNumber::fromString(tag.startsWith('v')?tag.mid(1):tag);
        if (latest<=QVersionNumber::fromString(QApplication::applicationVersion())) {
            if (!silent) sh.st.log(local("Встановлено актуальну версію","Already up to date").toStdString());
            updateBtn->setText(local("Актуальна версія ✓","Up to date ✓"));
            return;
        }
        updateBtn->setText(local("Оновлення · ","Update · ")+tag);
        if (locked() || (silent && !autoInstall)) { sh.st.log(updateBtn->text().toStdString()); return; }
        if (!silent && QMessageBox::question(this,"CyberLauncher",local("Завантажити й встановити %1? Збережемо копію поточної версії.","Download and install %1? The current version will be backed up.").arg(tag),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (locked()) return;
#if defined(_WIN32)
        const std::string name="CyberLauncher-windows.zip";
#elif defined(__APPLE__)
        const std::string name=std::string("CyberLauncher-macos-")+(std::string(core::kArch)=="arm64"?"arm64":"intel")+".zip";
#else
        const std::string name="CyberLauncher-linux-x64.zip";
#endif
        for (const auto& asset : release.at("assets")) {
            if (asset.value("name","")!=name || !asset.contains("digest") || !asset["digest"].is_string()) continue;
            auto url=asset.at("browser_download_url").get<std::string>();
            auto digest=asset.at("digest").get<std::string>();
            auto size=asset.at("size").get<std::uintmax_t>();
            if (url.rfind("https://github.com/DenyRun0/CyberLauncher/releases/download/",0)!=0 ||
                digest.rfind("sha256:",0)!=0 || digest.size()!=71) continue;
            updateBtn->setEnabled(false);
            extraBusy=true;
            sh.st.setText(local("Оновлюю лаунчер…","Updating launcher…").toStdString());
            background(this,[name,size,digest,url]{
                auto dir=core::rootDir()/"updates"/core::safeName(digest.substr(7),false);
                auto target=dir/name;
                core::PendingFile tmp(target);
                if (!core::downloadFile(url,tmp.path,size)) throw std::runtime_error("Download failed");
                QFile f(qs(core::u8(tmp.path)));
                QCryptographicHash hash(QCryptographicHash::Sha256);
                if (!f.open(QIODevice::ReadOnly) || !hash.addData(&f) || hash.result().toHex().toStdString()!=digest.substr(7))
                    throw std::runtime_error("SHA-256 mismatch");
                f.close();
                core::fs::rename(tmp.path,target);
                return installRelease(target,digest.substr(7));
            },[this](auto backupDir){
                extraBusy=false;
                sh.st.log("Backup · "+core::u8(backupDir));
                updateBtn->setText(local("Перезапусти лаунчер","Restart launcher"));
                QMessageBox::information(this,"CyberLauncher",local("Оновлення встановлено. Закрий і знову відкрий лаунчер.","Update installed. Close and reopen CyberLauncher."));
            },[this,silent](QString msg){
                extraBusy=false;
                updateBtn->setEnabled(true);
                sh.st.log(local("Автоматичне встановлення не вдалося · ","Automatic installation failed · ").toStdString()+msg.toStdString());
                if (!silent) { error(this,msg);openPath(core::rootDir()/"updates"); }
            });
            return;
        }
        if (!silent) QDesktopServices::openUrl(QUrl("https://github.com/DenyRun0/CyberLauncher/releases/latest"));
    },fail);
}

static QByteArray varInt(quint32 n) {
    QByteArray bytes;
    do {
        bytes.append(char((n&127)|(n>127?128:0)));
        n>>=7;
    } while (n);
    return bytes;
}

static int readNumber(const QByteArray& data,int& pos) {
    quint32 n=0;
    for (int i=0;i<5 && pos<data.size();++i) {
        auto byte=quint8(data[pos++]);
        n|=quint32(byte&127)<<(7*i);
        if (!(byte&128)) return n<=1024*1024?int(n):-1;
    }
    return -1;
}

struct ServerInfo {
    QString players,motd;
    int latency=-1;
    QImage icon;
};
static QString plainMotd(const core::json& text,int depth=0) {
    if (depth>12) return {};
    QString result;
    if (text.is_string()) result=qs(text.get<std::string>());
    if (text.is_array()) for (const auto& part:text) {
        result+=plainMotd(part,depth+1);
        if (result.size()>340) break;
    }
    if (text.is_object()) {
        if (text.contains("text")) result=plainMotd(text.at("text"),depth+1);
        if (text.contains("extra")) result+=plainMotd(text.at("extra"),depth+1);
    }
    if (!depth) result.remove(QRegularExpression("§[0-9a-fk-orxA-FK-ORX]"));
    return result.left(340);
}
static ServerInfo serverInfo(const core::json& data) {
    ServerInfo result;
    if (data.contains("players")) {
        const auto& players=data.at("players");
        result.players=QString("%1 / %2").arg(players.value("online",0)).arg(players.value("max",0));
    }
    if (data.contains("description")) result.motd=plainMotd(data.at("description")).simplified();
    auto icon=qs(data.value("favicon",""));
    if (icon.startsWith("data:image/png;base64,") && icon.size()<128*1024) {
        auto bytes=QByteArray::fromBase64(icon.section(',',1).toLatin1());
        QBuffer stream(&bytes);stream.open(QIODevice::ReadOnly);
        QImageReader reader(&stream,"png");
        if (reader.size()==QSize(64,64)) result.icon=reader.read();
    }
    return result;
}

static ServerInfo pingServer(const QString& address) {
    QUrl url("tcp://"+address);
    auto host=url.host().toUtf8();
    int port=url.port(25565);
    QTcpSocket socket;
    if (host.isEmpty() || port<1 || port>65535 || host.size()>255) return {};
    socket.setReadBufferSize(1024*1024);
    socket.connectToHost(url.host(),quint16(port));
    if (!socket.waitForConnected(3500)) return {};
    auto hello=varInt(0)+varInt(767)+varInt(quint32(host.size()))+host+char(port>>8)+char(port&255)+char(1);
    socket.write(varInt(quint32(hello.size()))+hello+QByteArray::fromHex("0100"));
    socket.flush();
    QElapsedTimer clock; clock.start();
    QByteArray reply;
    while (reply.size()<1024*1024 && clock.elapsed()<4000) {
        if (!socket.bytesAvailable() && !socket.waitForReadyRead(4000-int(clock.elapsed()))) break;
        reply+=socket.read(1024*1024-reply.size());
        int pos=0, size=readNumber(reply,pos);
        if (size<0 || reply.size()<pos+size) continue;
        if (readNumber(reply,pos)!=0) break;
        int len=readNumber(reply,pos);
        if (len<0 || len>reply.size()-pos) break;
        auto data=core::json::parse(reply.mid(pos,len).toStdString());
        auto result=serverInfo(data);
        // Server List Ping, echo a fresh eight-byte payload, time just that exchange.
        QByteArray ping=QByteArray::fromHex("0901");
        for (int i=0;i<8;++i) ping.append(char(QRandomGenerator::global()->bounded(256)));
        clock.restart();socket.write(ping);socket.flush();
        QByteArray pong;
        while (pong.size()<ping.size() && clock.elapsed()<1500) {
            if (!socket.bytesAvailable() && !socket.waitForReadyRead(qMax(1,1500-int(clock.elapsed())))) break;
            pong+=socket.read(ping.size()-pong.size());
        }
        if (pong==ping) result.latency=int(clock.elapsed());
        return result;
    }
    return {};
}

#ifdef CYBER_INTEL_UI
// A loopback-only status response for the packaged smoke test.
bool MainWindow::smokeServer() {
    if (core::testRoot.empty()) return false;
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost,0)) return false;
    auto host="127.0.0.1:"+QString::number(server.serverPort());
    auto future=QtConcurrent::run([host]{return pingServer(host);});
    if (!server.waitForNewConnection(2500)) return false;
    auto* peer=server.nextPendingConnection();
    if (!peer || (!peer->bytesAvailable() && !peer->waitForReadyRead(2000))) return false;
    peer->readAll();
    QImage tile(64,64,QImage::Format_RGB32);
    tile.fill(QColor("#32ae88"));
    QByteArray bytes;
    QBuffer out(&bytes);out.open(QIODevice::WriteOnly);tile.save(&out,"PNG");
    core::json data={{"players",{{"online",6},{"max",20}}},
                     {"description",{{"text","§aLocal "},{"extra",core::json::array({{{"text","server"}}})}}},
                     {"favicon","data:image/png;base64,"+bytes.toBase64().toStdString()}};
    auto text=QByteArray::fromStdString(data.dump());
    auto packet=varInt(0)+varInt(quint32(text.size()))+text;
    peer->write(varInt(quint32(packet.size()))+packet);peer->flush();
    QByteArray echo;
    while (echo.size()<10) {
        if (!peer->bytesAvailable() && !peer->waitForReadyRead(1800)) return false;
        echo+=peer->read(10-echo.size());
    }
    peer->write(echo);peer->flush();
    const auto result=future.result();
    qInfo()<<"Server fixture"<<result.players<<result.motd<<result.latency<<result.icon.size();
    return result.players=="6 / 20" && result.motd=="Local server" && result.latency>=0 && result.icon.size()==QSize(64,64);
}
#endif

void MainWindow::showServers() {
    QDialog dialog(this);
    dialog.setWindowTitle(serverBtn->text());
    dialog.setMinimumSize(740,450);
    QVBoxLayout layout(&dialog);
    auto* heading=new QLabel(local("Мої сервери","My servers"));
    heading->setObjectName("dialogHeading");
    layout.addWidget(heading);
    auto* note=new QLabel(local("Вибери сервер для Quick Play у Minecraft 1.20+.",
                                "Choose a server for Quick Play in Minecraft 1.20+."));
    note->setObjectName("detail");
    layout.addWidget(note);
    QListWidget list;
    list.setIconSize({54,54});
    layout.addWidget(&list,1);
    QLineEdit address;
    address.setPlaceholderText("example.org:25565");
    layout.addWidget(&address);
    auto* buttons=new QHBoxLayout;
    layout.addLayout(buttons);
    auto action=[&](QString caption,auto func){
        auto* button=new QPushButton(caption);
        buttons->addWidget(button);
        connect(button,&QPushButton::clicked,&dialog,func);
    };
    auto probe=[&](const QString& host){
        auto setResult=[&list,host](ServerInfo info){
            for (int i=0;i<list.count();++i) {
                auto* item=list.item(i);
                if (item->data(Qt::UserRole).toString()!=host) continue;
                auto state=info.players.isEmpty() && info.motd.isEmpty()?local("Недоступний","Unavailable"):
                    (info.players.isEmpty()?local("Онлайн","Online"):info.players);
                if (info.latency>=0) state+=local("    ·    %1 мс","    ·    %1 ms").arg(info.latency);
                item->setText(host+"    ·    "+state+"\n"+info.motd);
                item->setToolTip(Qt::convertFromPlainText(info.motd));
                if (!info.icon.isNull()) item->setIcon(QIcon(QPixmap::fromImage(info.icon)));
            }
        };
        background(&dialog,[host]{return pingServer(host);},setResult,[setResult](QString){setResult({});});
    };
    auto refresh=[&]{
        list.clear();
        for (const auto& s:servers) {
            if (!s.is_string()) continue;
            auto host=qs(s.get<std::string>());
            auto* item=new QListWidgetItem(QIcon(":/logo.png"),host+"    ·    …",&list);
            item->setData(Qt::UserRole,host);
            item->setSizeHint({0,78});
            probe(host);
        }
    };
    refresh();
    action(local("Додати","Add"),[&]{
        auto entry=address.text().trimmed();
        QUrl url("tcp://"+entry,QUrl::StrictMode);
        if (!url.isValid() || url.host().isEmpty() || url.port(25565)<1 || !url.userInfo().isEmpty() ||
            !url.path().isEmpty() || url.hasQuery() || url.hasFragment() || entry.size()>255) {
            error(&dialog,local("Перевір адресу","Check the address")); return;
        }
        if (std::find(servers.begin(),servers.end(),entry.toStdString())==servers.end()) servers.push_back(entry.toStdString());
        saveConfig();refresh();address.clear();
    });
    action(local("Оновити","Refresh"),[&]{
        if (!list.currentItem()) {refresh();return;}
        probe(list.currentItem()->data(Qt::UserRole).toString());
    });
    action(local("Копіювати","Copy"),[&]{
        if (list.currentItem()) QApplication::clipboard()->setText(list.currentItem()->data(Qt::UserRole).toString());
    });
    action(local("Прибрати","Remove"),[&]{
        if (list.currentRow()<0) return;
        const auto wanted=list.currentItem()->data(Qt::UserRole).toString().toStdString();
        auto found=std::find(servers.begin(),servers.end(),wanted);
        if (found!=servers.end()) servers.erase(found);
        saveConfig();refresh();
    });
    QString selected;
    buttons->addStretch();
    action(local("Приєднатися","Join"),[&] {
        if (!list.currentItem()) return;
        if (locked() || currentVersionId().isEmpty() || ui->nickEdit->text().trimmed().isEmpty()) {
            error(&dialog,local("Зачекай на завершення завдань і перевір нікнейм та версію.",
                                "Wait for tasks to finish and check the player name and version."));
            return;
        }
        auto entry=list.currentItem()->data(Qt::UserRole).toString();
        QUrl url("tcp://"+entry,QUrl::StrictMode);
        if (!url.isValid() || url.host().isEmpty() || url.port(25565)<1 || !url.userInfo().isEmpty() ||
            !url.path().isEmpty() || url.hasQuery() || url.hasFragment() || entry.size()>255) {
            error(&dialog,local("Перевір адресу","Check the address"));return;
        }
        selected=entry;
        dialog.accept();
    });
    if (dialog.exec()==QDialog::Accepted && !selected.isEmpty()) {
        ui->navPlay->click();
        launchGame({},selected);
    }
}
