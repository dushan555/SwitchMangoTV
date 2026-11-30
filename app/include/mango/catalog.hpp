#pragma once
#include "resolver.hpp"
#include <regex>
#include <set>
#include <vector>
#include <sys/stat.h>

constexpr auto sessionFile="sdmc:/switch/MangoTV/session.cookies";
constexpr auto loginParams="?_support=10000000&src=pcweb&invoker=pcweb";
struct Web {
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> c{curl_easy_init(),curl_easy_cleanup};
    Web() {
        if(!c) throw std::runtime_error("Network initialization failed");
        curl_easy_setopt(c.get(),CURLOPT_CAINFO,"romfs:/ca.pem");
        curl_easy_setopt(c.get(),CURLOPT_USERAGENT,userAgent);
        curl_easy_setopt(c.get(),CURLOPT_ACCEPT_ENCODING,"");
        curl_easy_setopt(c.get(),CURLOPT_TIMEOUT,10L);
        curl_easy_setopt(c.get(),CURLOPT_NOSIGNAL,1L);
        curl_easy_setopt(c.get(),CURLOPT_FAILONERROR,1L);
        curl_easy_setopt(c.get(),CURLOPT_WRITEFUNCTION,collect);
        curl_easy_setopt(c.get(),CURLOPT_COOKIEFILE,"");
    }
    string get(const string& url) {
        string body;
        curl_easy_setopt(c.get(),CURLOPT_URL,url.c_str());
        curl_easy_setopt(c.get(),CURLOPT_WRITEDATA,&body);
        auto rc=curl_easy_perform(c.get());
        if(rc!=CURLE_OK) throw std::runtime_error(curl_easy_strerror(rc));
        return body;
    }
    json api(const string& url) {return json::parse(get(url));}
};
struct Channel {string name,id;};
struct Card {string title,url,image;};
inline std::vector<Channel> channels(Web& web) {
    auto data=web.api("https://dc.bz.mgtv.com/dynamic/v1/channel/vrsList/PCweb_1.0/10/5.0/1000000/0/4/0/0?cType=0");
    std::vector<Channel> result;
    for(auto& ch:data.at("data")) result.push_back({ch.at("title"),ch.at("vclassId")});
    if(result.empty()) throw std::runtime_error("Empty channel list");
    return result;
}
inline const std::regex episode(R"(^https?://(www\.)?mgtv\.com/[bl]/[0-9]+/([0-9]+)\.html([?#].*)?$)");
inline void findCards(const json& node,std::vector<Card>& cards,std::set<string>& seen) {
    if(node.is_object()) {
        string url=node.value("videoUrl",string{});
        if(url.rfind("//",0)==0) url="https:"+url;
        if(url.rfind("/b/",0)==0) url="https://www.mgtv.com"+url;
        static const std::regex album(R"(^https?://www\.mgtv\.com/b/[0-9]+/$)");
        if(std::regex_match(url,album) && node.contains("childId")){
            auto id=node["childId"]; string value=id.is_string()?id.get<string>():id.dump();
            if(value!="0" && value.find_first_not_of("0123456789")==string::npos) url+=value+".html";
        }
        if(std::regex_match(url,episode) && seen.insert(url).second)
            cards.push_back({node.value("name",string{"播放"}),url,node.value("imageH",string{})});
    }
    if(node.is_structured()) for(auto& item:node) findCards(item,cards,seen);
}
inline std::vector<Card> feed(Web& web,const Channel& channel) {
    auto data=web.api("https://dc.bz.mgtv.com/dynamic/v1/channel/index/guest/PCweb_1.0/10/1000000/space/0/4/"+channel.id);
    std::vector<Card> cards; std::set<string> seen;
    findCards(data.at("data"),cards,seen);
    return cards;
}
