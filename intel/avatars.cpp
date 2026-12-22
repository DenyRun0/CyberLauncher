#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include "view.h"
#include <QFile>
#include <QBuffer>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

// The minimal Qt package only contains JPEG, PNG and GIF support. macOS
// ImageIO also decodes WebP and identifies old cached images by content.
QImage desktopui::readProjectIcon(const QString& path,int edge) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>8*1024*1024) return {};
    const auto bytes=file.readAll();
    if (bytes.isEmpty()) return {};
    CFDataRef data=CFDataCreateWithBytesNoCopy(kCFAllocatorDefault,
        reinterpret_cast<const UInt8*>(bytes.constData()),bytes.size(),kCFAllocatorNull);
    if (!data) return {};
    CGImageSourceRef src=CGImageSourceCreateWithData(data,nullptr);
    CFRelease(data);
    if (!src) return {};
    CFNumberRef number=CFNumberCreate(kCFAllocatorDefault,kCFNumberIntType,&edge);
    const void* keys[]={kCGImageSourceCreateThumbnailFromImageAlways,kCGImageSourceThumbnailMaxPixelSize,
                        kCGImageSourceCreateThumbnailWithTransform};
    const void* values[]={kCFBooleanTrue,number,kCFBooleanTrue};
    CFDictionaryRef options=CFDictionaryCreate(kCFAllocatorDefault,keys,values,3,
                              &kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CGImageRef image=CGImageSourceCreateThumbnailAtIndex(src,0,options);
    CFRelease(options);
    CFRelease(number);
    CFRelease(src);
    if (!image) return {};
    const auto w=CGImageGetWidth(image),h=CGImageGetHeight(image);
    QImage pixels;
    if (w && h && w<=size_t(edge) && h<=size_t(edge)) {
        QImage bitmap(int(w),int(h),QImage::Format_RGBA8888_Premultiplied);
        bitmap.fill(Qt::transparent);
        auto color=CGColorSpaceCreateDeviceRGB();
        auto context=CGBitmapContextCreate(bitmap.bits(),w,h,8,bitmap.bytesPerLine(),color,
                              kCGBitmapByteOrder32Big|static_cast<uint32_t>(kCGImageAlphaPremultipliedLast));
        CGColorSpaceRelease(color);
        if (context) {
            CGContextDrawImage(context,CGRectMake(0,0,w,h),image);
            CGContextRelease(context);
            pixels=std::move(bitmap);
        }
    }
    CGImageRelease(image);
    return pixels;
}

namespace {
// Inspect archives in place, without running Java or extracting paths to disk.
QByteArray member(const QString& file,const QString& path,int limit) {
    static const QRegularExpression allowed("^[A-Za-z0-9_][A-Za-z0-9_./ -]*$");
    if (!allowed.match(path).hasMatch() || path.contains("..") || path.size()>260) return {};
    QProcess proc;
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.start("/usr/bin/unzip",{"-p",file,path},QIODevice::ReadOnly);
    QElapsedTimer clock;
    clock.start();
    QByteArray result;
    while (proc.state()!=QProcess::NotRunning) {
        proc.waitForReadyRead(50);
        result+=proc.readAllStandardOutput();
        if (clock.elapsed()>1200 || result.size()>limit) {
            proc.kill();
            proc.waitForFinished(200);
            return {};
        }
    }
    result+=proc.readAllStandardOutput();
    if (proc.exitCode()!=0 || result.size()>limit) return {};
    return result;
}

QImage localIcon(const QString& file) {
    auto source=core::fs::u8path(file.toStdString());
    const auto cache=core::rootDir()/"cache"/"projects";
    if (core::fs::is_directory(cache) && QFileInfo(file).size()<128*1024*1024) {
        std::ifstream metadata(cache/(core::sha1File(source)+".json"));
        if (metadata) {
            auto data=core::json::parse(metadata,nullptr,false);
            if (data.is_object()) {
                const auto icon=core::cachedIcon(data.value("id",std::string()));
                if (!icon.empty()) {
                    auto img=desktopui::readProjectIcon(extras::qs(core::u8(icon)));
                    if (!img.isNull()) return img.scaled(96,96,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                }
            }
        }
    }
    QString path="pack.png";
    if (!file.endsWith(".zip")) {
        auto metadata=QJsonDocument::fromJson(member(file,"fabric.mod.json",256*1024)).object();
        auto artwork=metadata.value("icon");
        path=artwork.toString("icon.png");
        int best=0;
        auto choices=artwork.toObject();
        for (auto it=choices.begin();it!=choices.end();++it) {
            if (it.key().toInt()>best && it.value().isString()) {
                best=it.key().toInt();
                path=it.value().toString();
            }
        }
    }
    auto bytes=member(file,path,2*1024*1024);
    if (bytes.isEmpty()) return {};
    QBuffer buf(&bytes);
    buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf,"png");
    auto size=reader.size();
    if (size.isEmpty() || size.width()>2048 || size.height()>2048) return {};
    reader.setScaledSize(size.scaled(96,96,Qt::KeepAspectRatio));
    return reader.read();
}
}

void MainWindow::loadLocalAvatars() {
    Target target;
    if (!currentTarget(target) || !core::testRoot.empty()) return;
    auto* d=desktop;
    auto* list=ui->installedList;
    const auto dir=target.dir/core::contentFolder(contentType());
    QStringList files;
    QString key=extras::qs(core::u8(dir));
    for (int i=0;i<list->count();++i) {
        const auto name=list->item(i)->text();
        QFileInfo info(extras::qs(core::u8(dir/core::fs::u8path(name.toStdString()))));
        if (info.isSymLink() || !info.isFile()) continue;
        files.append(info.absoluteFilePath());
        key+='\n'+name+'|'+QString::number(info.size())+'|'+QString::number(info.lastModified().toMSecsSinceEpoch());
    }
    auto apply=[list,d] {
        for (int i=0;i<list->count();++i) {
            auto* row=list->item(i);
            auto it=d->fileIcons.constFind(row->text());
            if (it!=d->fileIcons.cend()) row->setIcon(it.value());
        }
    };
    if (key==d->avatarKey) {apply();return;}
    d->avatarKey=key;
    d->fileIcons.clear();
    const auto revision=++d->avatarRevision;
    extras::background(this,[files] {
        QHash<QString,QImage> results;
        for (const auto& file:files) {
            try {
                auto icon=localIcon(file);
                if (!icon.isNull()) results.insert(QFileInfo(file).fileName(),icon);
            } catch (...) { /* Keep the initials for unreadable files. */ }
        }
        return results;
    },[d,revision,apply](const QHash<QString,QImage>& results) {
        if (revision!=d->avatarRevision) return;
        for (auto it=results.cbegin();it!=results.cend();++it)
            d->fileIcons.insert(it.key(),QIcon(QPixmap::fromImage(it.value())));
        apply();
    },[](const QString&){});
}
