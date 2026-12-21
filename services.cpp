#include "extras.h"
#include <QClipboard>
#include <QColorDialog>
#include <QCryptographicHash>
#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QVersionNumber>
#include <QTimer>
using namespace extras;

void MainWindow::setAccent(const QString& value) {
    QColor color(value);
    if (!color.isValid()) return;
    accent=color.name();
    auto theme=baseStyle;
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
    layout->addRow(updateMods);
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
    autoMods=updateMods->isChecked();
    discordId=discord->text().trimmed();
    setAccent(color);
    QPixmap pix(wallpaper.isEmpty()?":/bg.jpg":wallpaper);
    if (!pix.isNull()) { backgroundPath=wallpaper; bgSource=pix; rebuildBackground(); update(); }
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

// Перевірка версії автоматична. Запуск файлу виконує користувач.
void MainWindow::checkRelease(bool silent) {
    if (!updateBtn->isEnabled()) return;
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
        if (silent) { sh.st.log(updateBtn->text().toStdString()); return; }
        if (QMessageBox::question(this,"CyberLauncher",local("Доступна версія %1. Завантажити архів?","Version %1 is available. Download archive?").arg(tag))!=QMessageBox::Yes) return;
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
                return dir;
            },[this](auto dir){updateBtn->setEnabled(true);openPath(dir);},
              [this](QString msg){updateBtn->setEnabled(true);error(this,msg);});
            return;
        }
        QDesktopServices::openUrl(QUrl("https://github.com/DenyRun0/CyberLauncher/releases/latest"));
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

static QString pingServer(const QString& address) {
    QUrl url("tcp://"+address);
    auto host=url.host().toUtf8();
    int port=url.port(25565);
    QTcpSocket socket;
    socket.connectToHost(url.host(),quint16(port));
    if (!socket.waitForConnected(3500)) return "—";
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
        auto players=data.at("players");
        return QString("%1 / %2").arg(players.at("online").get<int>()).arg(players.at("max").get<int>());
    }
    return "—";
}

void MainWindow::showServers() {
    QDialog dialog(this);
    dialog.setWindowTitle(serverBtn->text());
    dialog.setMinimumWidth(470);
    QVBoxLayout layout(&dialog);
    QListWidget list;
    layout.addWidget(&list);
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
    auto refresh=[&]{
        list.clear();
        for (const auto& s:servers) {
            if (!s.is_string()) continue;
            auto host=qs(s.get<std::string>());
            auto* item=new QListWidgetItem(host,&list);
            item->setData(Qt::UserRole,host);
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
    action(local("Онлайн","Players"),[&]{
        if (!list.currentItem()) return;
        auto host=list.currentItem()->data(Qt::UserRole).toString();
        auto setResult=[&list,host](QString result){
            for (int i=0;i<list.count();++i)
                if (list.item(i)->data(Qt::UserRole).toString()==host) list.item(i)->setText(host+"   ·   "+result);
        };
        setResult("…");
        background(&dialog,[host]{return pingServer(host);},setResult,[setResult](QString){setResult("—");});
    });
    action(local("Копіювати","Copy"),[&]{
        if (list.currentItem()) QApplication::clipboard()->setText(list.currentItem()->data(Qt::UserRole).toString());
    });
    action(local("Прибрати","Remove"),[&]{
        if (list.currentRow()<0) return;
        servers.erase(size_t(list.currentRow()));saveConfig();refresh();
    });
    dialog.exec();
}
