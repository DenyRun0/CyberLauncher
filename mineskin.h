#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QUrl>
#include <QSet>

namespace mineskin {
inline QUrl endpoint(bool popular, const QString& filter, const QString& after) {
    QUrl url(popular ? "https://api.mineskin.org/v2/skins/popular" :
                       "https://api.mineskin.org/v2/skins");
    QUrlQuery q;
    q.addQueryItem("size","128");
    if (!filter.isEmpty()) q.addQueryItem("filter",filter);
    if (!after.isEmpty()) q.addQueryItem("after",after);
    url.setQuery(q);
    return url;
}

struct Entry { QString name, hash; };
struct Page {
    bool valid = false;
    QList<Entry> entries;
    QString next;
};

inline Page parse(const QByteArray& data) {
    const auto root=QJsonDocument::fromJson(data).object();
    if (!root["success"].toBool() || !root["skins"].isArray()) return {};
    static const QRegularExpression hashPattern("^[0-9a-f]{56,64}$");
    static const QRegularExpression cursorPattern("^[0-9a-f]{32}$");
    Page result;
    QSet<QString> seen;
    const auto skins=root["skins"].toArray();
    for (const auto& skin:skins) {
        auto obj=skin.toObject();
        auto hash=obj["texture"].toString();
        if (!hashPattern.match(hash).hasMatch() || seen.contains(hash)) continue;
        seen.insert(hash);
        auto name=obj["name"].toString().simplified().left(40);
        if (name.isEmpty() || name=="GeneratedSkin") name="Skin "+hash.left(7);
        result.entries.append(Entry{name,hash});
    }
    auto cursor=root["pagination"].toObject()["next"].toObject()["after"].toString();
    if (cursorPattern.match(cursor).hasMatch()) result.next=cursor;
    result.valid=skins.isEmpty() || !result.entries.isEmpty();
    return result;
}
}
