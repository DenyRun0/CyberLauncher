#pragma once
#include "mainwindow.h"
#include "i18n.h"
#include "ui_mainwindow.h"
#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

namespace extras {
inline QString local(const char* uk, const char* en) {
    return QString::fromUtf8(i18n::lang()==i18n::Lang::En?en:uk);
}
inline QString qs(const std::string& s) { return QString::fromStdString(s); }
inline void openPath(const core::fs::path& p) { QDesktopServices::openUrl(QUrl::fromLocalFile(qs(core::u8(p)))); }
inline void error(QWidget* w,const QString& msg) {
    QMessageBox b(QMessageBox::Warning,"CyberLauncher",msg,QMessageBox::Ok,w);
    b.setTextFormat(Qt::PlainText);
    b.exec();
}

// Результати передаємо головному потоку, дочірній watcher не переживає вікно.
template<class Task,class Done,class Failed>
void background(QObject* owner,Task task,Done done,Failed failed) {
    using R=decltype(task());
    using Result=std::pair<R,QString>;
    auto* watcher=new QFutureWatcher<Result>(owner);
    QObject::connect(watcher,&QFutureWatcher<Result>::finished,owner,[=]{
        watcher->deleteLater();
        auto result=watcher->result();
        if (!result.second.isEmpty()) { failed(result.second); return; }
        try { done(result.first); }
        catch (const std::exception& e) { failed(QString::fromUtf8(e.what())); }
    });
    watcher->setFuture(QtConcurrent::run([task]() -> Result {
        try { return {task(),QString()}; }
        catch (const std::exception& e) { return {R{},QString::fromUtf8(e.what())}; }
    }));
}
} // namespace extras
