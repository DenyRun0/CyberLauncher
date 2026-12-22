#pragma once
#include "downloads.hpp"

namespace core {
// Сеанс існує лише в оперативній пам'яті. Пароль вводиться на сайті Microsoft.
struct Account {
    std::string name, uuid="00000000-0000-0000-0000-000000000000", token="0", xuid="0", clientId="0";
    std::chrono::steady_clock::time_point expires{};
    bool active() const { return !name.empty() && token!="0" && std::chrono::steady_clock::now()<expires; }
};

inline json requestJson(const std::string& url, const std::string& body, const std::string& bearer = {},
                        bool form=false) {
    auto* c=curlHandle();
    setCommon(c,url);
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(c,CURLOPT_FAILONERROR,0L);
    curl_slist* list=nullptr;
    auto add = [&](const std::string& header){
        auto* next=curl_slist_append(list,header.c_str());
        if (!next) { curl_slist_free_all(list); throw std::bad_alloc(); }
        list=next;
    };
    add(form?"Content-Type: application/x-www-form-urlencoded":"Content-Type: application/json");
    if (!bearer.empty()) add("Authorization: Bearer "+bearer);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(list,&curl_slist_free_all);
    curl_easy_setopt(c,CURLOPT_HTTPHEADER,list);
    if (!body.empty()) curl_easy_setopt(c,CURLOPT_POSTFIELDS,body.c_str());
    std::string response;
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,writeStr);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,&response);
    auto code=curl_easy_perform(c);
    long http=0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&http);
    curl_easy_reset(c);
    if (code!=CURLE_OK) throw std::runtime_error(curl_easy_strerror(code));
    auto data=json::parse(response,nullptr,false);
    if (form && http==400 && data.is_object() && data.contains("error")) return data;
    if (http<200 || http>=300 || data.is_discarded())
        throw std::runtime_error(url.substr(8,url.find('/',8)-8)+" · HTTP "+std::to_string(http));
    return data;
}

inline const std::string msBase="https://login.microsoftonline.com/consumers/oauth2/v2.0/";
inline json requestDevice(const std::string& client) {
    if (client.size()!=36 || client.find_first_not_of("abcdefABCDEF0123456789-")!=std::string::npos)
        throw std::runtime_error("Microsoft Client ID");
    auto d=requestJson(msBase+"devicecode","client_id="+urlEncode(client)+"&scope=XboxLive.signin","",true);
    if (!d.contains("user_code") || !d.contains("device_code"))
        throw std::runtime_error("Перевір Client ID та дозвіл на вхід через код пристрою.");
    return d;
}

template<class Request>
inline Account minecraftSession(const std::string& client, const std::string& ms, Request request) {
    json xbox={{"Properties",{{"AuthMethod","RPS"},{"SiteName","user.auth.xboxlive.com"},{"RpsTicket","d="+ms}}},
               {"RelyingParty","http://auth.xboxlive.com"},{"TokenType","JWT"}};
    auto xbl=request("https://user.auth.xboxlive.com/user/authenticate",xbox.dump(),"");
    json xsts={{"Properties",{{"SandboxId","RETAIL"},{"UserTokens",json::array({xbl.at("Token")})}}},
               {"RelyingParty","rp://api.minecraftservices.com/"},{"TokenType","JWT"}};
    auto auth=request("https://xsts.auth.xboxlive.com/xsts/authorize",xsts.dump(),"");
    auto claims=auth.at("DisplayClaims").at("xui").at(0);
    json login={{"identityToken","XBL3.0 x="+claims.at("uhs").template get<std::string>()+";"+auth.at("Token").template get<std::string>()}};
    const std::string base="https://api.minecraftservices.com/";
    auto session=request(base+"authentication/login_with_xbox",login.dump(),"");
    Account account;
    account.token=session.at("access_token").template get<std::string>();
    account.expires=std::chrono::steady_clock::now()+std::chrono::seconds(session.at("expires_in").template get<int>()-60);
    account.clientId=client;
    account.xuid=claims.value("xid","0");
    auto entitlements=request(base+"entitlements/mcstore","",account.token);
    bool owns=false;
    for (const auto& item:entitlements.at("items"))
        if (item.value("name","")=="game_minecraft" || item.value("name","")=="product_minecraft") owns=true;
    if (!owns) throw std::runtime_error("Minecraft Java Edition · немає підтвердження ліцензії");
    auto profile=request(base+"minecraft/profile","",account.token);
    account.uuid=profile.at("id").template get<std::string>();
    account.name=profile.at("name").template get<std::string>();
    if (!account.active() || account.uuid.size()!=32) throw std::runtime_error("Minecraft · профіль недоступний");
    return account;
}

inline Account finishLogin(const std::string& client, const json& device, const std::atomic<bool>& cancel) {
    using namespace std::chrono;
    auto until=steady_clock::now()+seconds(std::clamp(device.value("expires_in",900),1,1800));
    auto delay=seconds(std::clamp(device.value("interval",5),1,60));
    auto form="client_id="+urlEncode(client)+"&grant_type=urn:ietf:params:oauth:grant-type:device_code&device_code="+
              urlEncode(device.at("device_code").get<std::string>());
    while (steady_clock::now()+delay<until) {
        auto next=steady_clock::now()+delay;
        while (steady_clock::now()<next && !cancel && !g_cancel) std::this_thread::sleep_for(milliseconds(150));
        if (cancel || g_cancel) throw std::runtime_error("Скасовано");
        auto token=requestJson(msBase+"token",form,"",true);
        auto err=token.value("error","");
        if (err=="authorization_pending") continue;
        if (err=="slow_down") { delay+=seconds(5); continue; }
        if (!err.empty()) throw std::runtime_error("Microsoft · "+err);
        return minecraftSession(client,token.at("access_token").get<std::string>(),
            [](const std::string& url,const std::string& body,const std::string& bearer){
                return requestJson(url,body,bearer);
            });
    }
    throw std::runtime_error("Microsoft · час для входу вичерпано");
}
} // namespace core
