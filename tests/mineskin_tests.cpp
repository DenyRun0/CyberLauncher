#include "../mineskin.h"

int main() {
    QJsonArray entries;
    for (int i=0;i<128;++i)
        entries.append(QJsonObject{{"texture",QString::number(i,16).rightJustified(64,'0')}});
    entries.append(entries.at(0));
    entries.append(QJsonObject{{"texture","../bad"}});
    const QString cursor(32,'b');
    QJsonObject next{{"after",cursor}};
    QJsonObject body{{"success",true},{"skins",entries},{"pagination",QJsonObject{{"next",next}}}};
    auto page=mineskin::parse(QJsonDocument(body).toJson());
    if (!page.valid || page.entries.size()!=128 || page.next!=cursor) return 1;
    if (page.entries.first().name.isEmpty()) return 2;
    auto url=mineskin::endpoint(true,"blue fox",page.next);
    if (url.path()!="/v2/skins/popular" || QUrlQuery(url).queryItemValue("after")!=cursor ||
        QUrlQuery(url).queryItemValue("filter")!="blue fox") return 3;
    if (mineskin::parse("{}").valid || mineskin::parse("broken").valid) return 4;
    return 0;
}
