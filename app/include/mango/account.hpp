#pragma once
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <cstdio>
#include <memory>
#include <sys/stat.h>

namespace mangoAccount {
using nlohmann::json;
inline constexpr auto path="sdmc:/switch/MangoTV/account.json";
inline constexpr auto legacy="sdmc:/switch/MangoTV/session.cookies";
inline json read(){
    std::ifstream file(path);
    if(file){auto data=json::parse(file,nullptr,false);if(data.is_object()) return data;}
    return json::object();
}
inline void apply(CURL* curl){
    auto account=read();
    curl_easy_setopt(curl,CURLOPT_COOKIELIST,"ALL");
    if(account.contains("cookies") && account["cookies"].is_array()){
        for(auto& line:account["cookies"]) if(line.is_string())
            curl_easy_setopt(curl,CURLOPT_COOKIELIST,line.get_ref<const std::string&>().c_str());
    }else{
        curl_easy_setopt(curl,CURLOPT_COOKIEFILE,legacy);
        curl_easy_setopt(curl,CURLOPT_COOKIELIST,"RELOAD");
    }
}
inline void save(CURL* curl,const json& profile){
    json account={{"cookies",json::array()}};
    for(auto key:{"uid","uuid","nickname","avatar","vip_id","ticket"})
        if(profile.contains(key) && !profile[key].is_null()) account[key]=profile[key];
    curl_slist* lines=nullptr;
    curl_easy_getinfo(curl,CURLINFO_COOKIELIST,&lines);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> list(lines,curl_slist_free_all);
    for(auto* it=lines;it;it=it->next) account["cookies"].push_back(it->data);
    if(account["cookies"].empty() && account.value("ticket",std::string{}).empty())
        throw std::runtime_error("账号未返回可保存的会话");
    mkdir("sdmc:/switch/MangoTV",0777);
    const auto tmp=std::string(path)+".tmp";
    std::ofstream out(tmp,std::ios::trunc);out<<account.dump();out.close();
    if(!out || std::rename(tmp.c_str(),path)!=0){std::remove(tmp.c_str());throw std::runtime_error("无法保存本地账号");}
}
}
