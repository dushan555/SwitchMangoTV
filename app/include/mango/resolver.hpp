#pragma once
#include <curl/curl.h>
#include "account.hpp"
#include <mbedtls/base64.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <ctime>
#include <strings.h>
#include <string_view>
#include <vector>
#include <functional>
#include <memory>
#include <stdexcept>
using std::string;
using nlohmann::json;
constexpr auto userAgent = "Mozilla/5.0";
inline size_t collect(char* p,size_t size,size_t count,void* userdata) {
    auto& body=*static_cast<string*>(userdata);
    if(body.size()+size*count>4000000) return 0;
    body.append(p,size*count);
    return size*count;
}
inline string token(const string& did) {
    string input="did="+did+"|pno=1030|ver=0.3.0301|clit="+std::to_string(time(nullptr));
    unsigned char encoded[256]; size_t n;
    if(mbedtls_base64_encode(encoded,sizeof(encoded),&n,(const unsigned char*)input.data(),input.size())) throw std::runtime_error("Token encoding failed");
    string out((char*)encoded,n);
    for(char& c:out) { if(c=='+') c='_'; else if(c=='/') c='~'; else if(c=='=') c='-'; }
    std::reverse(out.begin(),out.end());
    return out;
}
// Inspect only the outgoing Cookie field. Retain the name count, never its values.
inline int countHdcn(CURL*,curl_infotype kind,char* bytes,size_t size,void* state){
    if(kind!=CURLINFO_HEADER_OUT) return 0;
    std::string_view headers(bytes,size);
    while(!headers.empty()){
        auto end=headers.find("\r\n");
        auto line=headers.substr(0,end);
        if(line.size()>=7 && strncasecmp(line.data(),"Cookie:",7)==0){
            line.remove_prefix(7);
            while(!line.empty()){
                auto separator=line.find(';');
                auto cookie=line.substr(0,separator);
                auto start=cookie.find_first_not_of(" \t");
                if(start!=cookie.npos && cookie.substr(start,5)=="HDCN=" && cookie.size()>start+5)
                    ++*static_cast<int*>(state);
                if(separator==line.npos) break;
                line.remove_prefix(separator+1);
            }
        }
        if(end==headers.npos) break;
        headers.remove_prefix(end+2);
    }
    return 0;
}
struct MangoStream {
    string url,quality;
    std::vector<string> available;
};
inline MangoStream resolve(const string& id,const string& did,const std::function<void(const string&)>& trace,const string& preferred,bool requirePreferred) {
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);
    auto c=handle.get();
    if(!c) throw std::runtime_error("Network initialization failed");
    curl_easy_setopt(c,CURLOPT_CAINFO,"romfs:/ca.pem");
    curl_easy_setopt(c,CURLOPT_USERAGENT,userAgent);
    mangoAccount::apply(c);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,18L);
    curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,collect);
    int hdcnCount=0;
    auto get=[&](const string& label,const string& url){
        trace(label+" 请求中");
        string body;
        curl_easy_setopt(c,CURLOPT_URL,url.c_str());
        curl_easy_setopt(c,CURLOPT_WRITEDATA,&body);
        auto rc=curl_easy_perform(c);
        if(label=="getSource"){
            curl_easy_setopt(c,CURLOPT_VERBOSE,0L);
            trace("getSource 发出的 HDCN 数量="+std::to_string(hdcnCount));
        }
        long status=0; double seconds=0;
        curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
        curl_easy_getinfo(c,CURLINFO_TOTAL_TIME,&seconds);
        trace(label+" HTTP "+std::to_string(status)+" · "+std::to_string(long(seconds*1000))+" ms · curl "+std::to_string(rc));
        if(rc!=CURLE_OK) throw std::runtime_error(curl_easy_strerror(rc));
        auto data=json::parse(body,nullptr,false);
        if(data.is_discarded()) throw std::runtime_error(label+" 返回了无效 JSON");
        if(data.contains("code") && data["code"].is_number()) trace(label+" 接口码 "+data["code"].dump());
        return data;
    };
    string base="https://pcweb.api.mgtv.com/player/";
    string args="?type=pch5&video_id="+id+"&tk2="+token(did);
    auto ticket=mangoAccount::read().value("ticket",string{});
    if(!ticket.empty()){
        std::unique_ptr<char,decltype(&curl_free)> encoded(curl_easy_escape(c,ticket.c_str(),0),curl_free);
        if(!encoded) throw std::runtime_error("账号参数编码失败");
        args+="&ticket="+string(encoded.get());
    }
    auto video=get("video",base+"video"+args);
    string pm=video.at("data").at("atc").at("pm2");
    char* escaped=curl_easy_escape(c,pm.c_str(),0);
    if(!escaped) throw std::runtime_error("Parameter encoding failed");
    args+="&pm2="+string(escaped);
    curl_free(escaped);
    curl_easy_setopt(c,CURLOPT_DEBUGFUNCTION,countHdcn);
    curl_easy_setopt(c,CURLOPT_DEBUGDATA,&hdcnCount);
    curl_easy_setopt(c,CURLOPT_VERBOSE,1L);
    auto source=get("getSource",base+"getSource"+args).at("data");
    string domain=source.at("stream_domain").at(0),path;
    MangoStream result;
    auto rank=[&](const string& name){
        if(name==preferred) return 5;
        if(name.find("蓝光")!=string::npos) return 4;
        if(name=="超清") return 3;
        if(name=="高清") return 2;
        return 1;
    };
    for(auto& stream:source.at("stream")) {
        if(!stream["url"].is_string() || stream["url"]=="") continue;
        string name=stream.value("name",string{});
        if(name.empty()) continue;
        if(std::find(result.available.begin(),result.available.end(),name)==result.available.end())
            result.available.push_back(name);
        if(path.empty() || rank(name)>rank(result.quality)){
            result.quality=name;path=stream["url"];
        }
    }
    if(path.empty()) throw std::runtime_error("No available stream");
    if(requirePreferred && result.quality!=preferred) throw std::runtime_error("该清晰度已不可用");
    result.url=get("CDN 调度",domain+path+(path.find('?')==string::npos?"?":"&")+"did="+did).at("info");
    trace("播放清晰度 · "+result.quality);
    return result;
}
