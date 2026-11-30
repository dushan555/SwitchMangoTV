#include <fstream>
#include "utils/config_helper.hpp"
#include <chrono>
#pragma once
#include <borealis.hpp>
#include <borealis/core/touch/tap_gesture.hpp>
#include <switch.h>
#include "view/video_view.hpp"
#include "utils/activity_helper.hpp"
#include "view/grid_dropdown.hpp"
#include "view/video_card.hpp"
#include "view/mpv_core.hpp"
#include "view/qr_image.hpp"
#include "utils/image_helper.hpp"
#include "mango/log.hpp"
#include "mango/catalog.hpp"

namespace mango {
inline void alert(const string& msg){
    log(msg);
    auto dialog=new brls::Dialog(msg);
    dialog->addButton("确定",[]{}); dialog->open();
}

inline MangoStream resolvePage(const string& page,const string& quality="蓝光",bool requireQuality=false){
            std::smatch match;
            if(!std::regex_match(page,match,episode)) throw std::runtime_error("请输入芒果 TV 剧集网址");
            u8 b[16];randomGet(b,sizeof(b));b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;
            char did[37];snprintf(did,sizeof(did),"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
            log("开始播放 · 视频 "+match[2].str());
            return resolve(match[2].str(),did,log,quality,requireQuality);
}

struct EpisodeEntry {
    string url,label,stamp,airDate;
    bool full;
    int number;
};
inline std::vector<EpisodeEntry> seriesEpisodes(const string& page){
    std::smatch id;
    if(!std::regex_match(page,id,episode)) return {};
    Web web;
    mangoAccount::apply(web.c.get());
    std::vector<EpisodeEntry> items;
    std::set<string> seen;
    static const std::regex numbered(R"(^第([0-9]{1,6})集$)");
    static const std::regex dated(R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}$)");
    int total=1;
    for(int n=1;n<=total;++n){
        auto data=web.api("https://pcweb.api.mgtv.com/episode/list?video_id="+id[2].str()+"&size=50&page="+std::to_string(n)).at("data");
        if(n==1) total=data.value("total_page",1);
        size_t before=items.size();
        for(auto& item:data.at("list")){
            string url=item.value("url",string{});
            if(url.rfind("/b/",0)==0 || url.rfind("/l/",0)==0) url="https://www.mgtv.com"+url;
            if(!std::regex_match(url,episode) || !seen.insert(url).second) continue;
            string tag=item.value("t4",string{});std::smatch match;
            int number=std::regex_match(tag,match,numbered)?std::stoi(match[1].str()):0;
            string stamp=item.value("ts",string{});
            items.push_back({url,item.value("t3",item.value("t1",string{"剧集"}))+"   "+item.value("time",string{}),
                stamp,std::regex_match(tag,dated)?tag:stamp.substr(0,10),item.value("isIntact",string{})=="1",number});
        }
        if(before==items.size() && data.at("list").empty()) break;
    }
    std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){
        return std::tie(a.full,a.number,a.airDate,a.stamp)>std::tie(b.full,b.number,b.airDate,b.stamp);
    });
    return items;
}

class Player : public brls::Activity {
    CONTENT_FROM_XML_RES("activity/video_activity.xml");
    BRLS_BIND(VideoView,video,"video");
    string title,page;
    MangoStream stream;
    string preferred="蓝光";
    std::vector<EpisodeEntry> episodes;
    decltype(APP_E->subscribe(std::function<void(const string&,void*)>{})) qualitySubscription{};
    void loadStream(double start=0){
        auto options="referrer="+page+",user-agent=Mozilla/5.0,network-timeout=15";
        if(start>0) options+=",start="+std::to_string(start);
        video->setQuality(stream.quality);
        MPVCore::instance().setUrl(stream.url,options);
    }
    void chooseQuality(){
        auto active=std::find(stream.available.begin(),stream.available.end(),stream.quality);
        BaseDropdown::text("清晰度",stream.available,[this](int i){
            if(i<0 || size_t(i)>=stream.available.size() || stream.available[i]==stream.quality) return;
            try{
                auto next=resolvePage(page,stream.available[i],true);
                double position=MPVCore::instance().getPlaybackTime();
                preferred=next.quality;
                stream=std::move(next);
                loadStream(position);
            }catch(const std::exception& e){alert(e.what());}
        },size_t(active-stream.available.begin()));
    }
    void chooseEpisode(){
        try{
            if(episodes.empty()) episodes=seriesEpisodes(page);
            if(episodes.empty()){alert("本节目暂无选集");return;}
            std::vector<string> labels;size_t current=0;
            for(const auto& ep:episodes){
                if(ep.url==page) current=labels.size();
                labels.push_back(ep.label);
            }
            BaseDropdown::text("选集",labels,[this](int i){
                if(i<0 || size_t(i)>=episodes.size() || episodes[i].url==page) return;
                try{
                    auto& ep=episodes[i];
                    auto next=resolvePage(ep.url,preferred);
                    page=ep.url;stream=std::move(next);title=ep.label;
                    video->setTitle(title);loadStream();
                }catch(const std::exception& e){alert(e.what());}
            },current);
        }catch(const std::exception& e){alert(e.what());}
    }
public:
    Player(string title,MangoStream stream,string page,std::vector<EpisodeEntry> list):title(std::move(title)),page(std::move(page)),stream(std::move(stream)),episodes(std::move(list)){}
    void onContentAvailable() override {
        auto& core=MPVCore::instance(); core.reset();
        video->setTitle(title);video->showOSD(true);video->setFullscreenIcon(true);
        video->hideDLNAButton();video->hideDanmakuButton();
        video->hideSubtitleSetting();video->hideVideoRelatedSetting();
        auto choose=[this](brls::View*){chooseEpisode();return true;};
        video->setSeasonAction(choose);
        auto* label=video->getView("show/episode");
        label->setVisibility(brls::Visibility::VISIBLE);
        label->getParent()->setVisibility(brls::Visibility::VISIBLE);
        label->registerClickAction(choose);
        label->addGestureRecognizer(new brls::TapGestureRecognizer(label));
        video->registerCommonActions(this);
        video->registerAction("返回",brls::BUTTON_B,[](auto*){brls::Application::popActivity();return true;},true);
        video->getFullscreenIcon()->getParent()->registerClickAction([](auto*){brls::Application::popActivity();return true;});
        log("VideoView / MPVCore 打开播放地址");
        qualitySubscription=APP_E->subscribe([this](const string& event,void*){if(event==VideoView::QUALITY_CHANGE) chooseQuality();});
        loadStream();
        brls::Application::giveFocus(video);
    }
    ~Player(){APP_E->unsubscribe(qualitySubscription);video->stop();}
};

class Login : public brls::Activity {
    struct Session {
        Web web;
        string code;
        std::chrono::steady_clock::time_point deadline;
    };
    std::function<void()> onSaved;
    std::shared_ptr<Session> active;
    std::shared_ptr<int> lifetime=std::make_shared<int>(0);
    size_t timer=0;
    BRLS_BIND(QRImage,image,"mine/qr");
    BRLS_BIND(brls::Label,hint,"mine/hint");
    void request(bool first){
        auto session=active;
        std::weak_ptr<int> live=lifetime;
        brls::async([this,live,session,first]{
            json result;
            string failure;
            try{
                string url=string("https://nuc.api.mgtv.com/")+(first?"GetMultiPic":"GetQrcodeResult")+loginParams;
                if(!first){
                    std::unique_ptr<char,decltype(&curl_free)> escaped(curl_easy_escape(session->web.c.get(),session->code.c_str(),0),curl_free);
                    if(!escaped) throw std::runtime_error("二维码编码失败");
                    url+="&rcode="+string(escaped.get())+"&t="+std::to_string(int64_t(time(nullptr))*1000);
                }
                result=session->web.api(url);
                if(!first && (result.at("code")==200 || result.at("code")=="200")){
                    auto& profile=result.at("data");
                    if(profile.is_object() && !profile.contains("nickname")){
                        string endpoint="https://nuc.api.mgtv.com/user/get_login_user?needVipIcon=1";
                        auto ticket=profile.value("ticket",string{});
                        if(!ticket.empty()){
                            std::unique_ptr<char,decltype(&curl_free)> value(curl_easy_escape(session->web.c.get(),ticket.c_str(),0),curl_free);
                            if(!value) throw std::runtime_error("账号参数编码失败");
                            endpoint="https://nuc.api.mgtv.com/GetUserInfo?ticket="+string(value.get());
                        }
                        auto info=session->web.api(endpoint);
                        if(info.value("code",0)==200 && info.at("data").is_object())
                            profile.update(info.at("data"));
                    }
                }
            }catch(const std::exception& e){failure=e.what();}
            brls::sync([this,live,session,first,result,failure]{
                if(live.expired() || session!=active) return;
                try{
                    if(!failure.empty()) throw std::runtime_error(failure);
                    string code=result.at("code").is_string()?result.at("code").get<string>():result.at("code").dump();
                    string msg=result.value("msg",string{});
                    log(string(first?"获取二维码":"轮询扫码状态")+" code="+code);
                    if(first){
                        if(code!="200") throw std::runtime_error(msg);
                        const auto& data=result.at("data");
                        session->code=data.at("rcode");
                        image->setImageFromQRContent(data.at("url").get<string>());
                        hint->setText("等待芒果 TV 手机客户端扫码");
                    }else if(code=="200"){
                        const auto& data=result.at("data");
                        auto bind=data.find("needRelate");
                        if(bind!=data.end() && (*bind==true || *bind==1 || *bind=="1"))
                            throw std::runtime_error("请先在手机端绑定账号");
                        auto profile=data;
                        mangoAccount::save(session->web.c.get(),profile);
                        log("扫码登录成功");onSaved();brls::Application::popActivity();return;
                    }else if(code=="203" || msg.find("扫码")!=string::npos || msg.find("确认")!=string::npos){
                        hint->setText(msg.empty()?"请在手机上确认":msg);
                    }else throw std::runtime_error(msg+" ("+code+")");
                    if(std::chrono::steady_clock::now()>=session->deadline) throw std::runtime_error("二维码已过期");
                    timer=brls::delay(3000,[this,live]{if(!live.expired()){timer=0;request(false);}});
                }catch(const std::exception& e){
                    string message=string("扫码登录 · ")+e.what();
                    log(message);hint->setText(message+"，可刷新重试");image->setImageFromQRContent("");
                }
            });
        });
    }
    void refresh(){
        if(timer){brls::cancelDelay(timer);timer=0;}
        active=std::make_shared<Session>();active->deadline=std::chrono::steady_clock::now()+std::chrono::minutes(3);
        hint->setText("正在获取二维码");image->setImageFromQRContent("");request(true);
    }
public:
    explicit Login(std::function<void()> saved):onSaved(std::move(saved)){}
    CONTENT_FROM_XML_RES("fragment/mango_login.xml");
    void onContentAvailable() override{
        getView("login/refresh")->registerClickAction([this](auto*){refresh();return true;});
        getView("login/back")->registerClickAction([](auto*){brls::Application::popActivity();return true;});
        refresh();
    }
    ~Login(){lifetime.reset();if(timer) brls::cancelDelay(timer);}
};

class ChannelCards : public RecyclingGridDataSource {
    std::vector<Card> cards;
    std::function<void(const Card&)> open;
public:
    ChannelCards(std::vector<Card> cards,std::function<void(const Card&)> open):cards(std::move(cards)),open(std::move(open)){}
    size_t getItemCount() override{return cards.size();}
    void clearData() override{cards.clear();}
    RecyclingGridItem* cellForRow(RecyclingGrid* grid,size_t i) override{
        auto cell=static_cast<RecyclingGridItemPGCVideoCard*>(grid->dequeueReusableCell("Card"));
        cell->setCard(cards[i].image,cards[i].title,"","","","");
        return cell;
    }
    void onItemSelected(RecyclingGrid*,size_t i) override{open(cards.at(i));}
};

class Home : public brls::Activity {
    Web web;
    std::vector<Channel> tabs;
    void search(const string& input){
        auto first=input.find_first_not_of(" \t\r\n");
        if(first==string::npos) return;
        string term=input.substr(first,input.find_last_not_of(" \t\r\n")-first+1);
        std::unique_ptr<char,decltype(&curl_free)> encoded(curl_easy_escape(web.c.get(),term.c_str(),0),curl_free);
        if(!encoded){alert("无法编码搜索词");return;}
        ProgramConfig::instance().addHistory(term);
        string url="https://so.mgtv.com/so?k="+string(encoded.get());
        WebCommonConfig config;
        WebCommonReply reply{};
        Result rc=webPageCreate(&config,url.c_str());
        if(R_SUCCEEDED(rc)) rc=webConfigSetWhitelist(&config,"^https://");
        if(R_SUCCEEDED(rc)) rc=webConfigSetCallbackUrl(&config,"https://www.mgtv.com/b/");
        if(R_SUCCEEDED(rc)) rc=webConfigShow(&config,&reply);
        if(R_FAILED(rc)){alert("无法打开芒果 TV 搜索页");return;}
        char last[4096]={};
        size_t size=0;
        if(R_SUCCEEDED(webReplyGetLastUrl(&reply,last,sizeof(last),&size)) && std::regex_match(last,episode))
            openVideo(last,term);
    }
    int index=0;
    RecyclingGrid* grid=nullptr;
    brls::Box* channelList=nullptr;
    brls::Label* heading=nullptr;
    brls::Button* accountButton=nullptr;
    bool legacyChecked=false;
    void updateAccount(){
        auto profile=mangoAccount::read();
        string name=profile.value("nickname",string{});
        accountButton->setText(profile.empty()?"扫码登录":(name.empty()?"我的账号":name));
        mangoAccount::apply(web.c.get());
    }
    void accountMenu(){
        auto data=mangoAccount::read();
        if(data.empty()){brls::Application::pushActivity(new Login([this]{updateAccount();}));return;}
        auto d=new brls::Dialog("当前账号  "+data.value("nickname",string{"芒果 TV 用户"}));
        d->addButton("返回",[]{});
        d->addButton("切换账号",[this]{brls::Application::pushActivity(new Login([this]{updateAccount();}));});
        d->open();
    }

    void openVideo(string page,string title,bool latest=false){
        try{
            std::vector<EpisodeEntry> list;
            if(latest){
                try{list=seriesEpisodes(page);}catch(const std::exception&){log("剧集列表不可用，打开节目原链接");}
                if(!list.empty()){page=list.front().url;title=list.front().label;}
            }
            auto url=resolvePage(page);
            brls::Application::pushActivity(new Player(title,url,page.substr(0,page.find_first_of("?#")),std::move(list)));
        }catch(const std::exception& e){alert(e.what());}
    }
    void load(int delta){
        try{
            if(tabs.empty()){
                tabs=channels(web);
                for(size_t i=0;i<tabs.size();++i){
                    auto button=new brls::Button();button->setText(tabs[i].name);
                    button->registerClickAction([this,i,button](auto*){button->playClickAnimation(false,true,true);load(int(i));return true;});
                    button->setMarginBottom(8);channelList->addView(button);
                }
            }
            auto cards=feed(web,tabs.at(delta));index=delta;
            heading->setText("芒果 TV   /   "+tabs[index].name+(cards.empty()?" · 暂无节目":""));
            grid->setDataSource(new ChannelCards(std::move(cards),[this](const Card& c){openVideo(c.url,c.title,true);}));
        }catch(const std::exception& e){alert(e.what());}
    }
public:
    brls::View* createContentView() override{
        auto root=new brls::Box(brls::Axis::COLUMN);root->setPadding(32);
        heading=new brls::Label();heading->setText("芒果 TV");root->addView(heading);
        auto bar=new brls::Box(brls::Axis::ROW);bar->setMarginTop(12);bar->setMarginBottom(20);root->addView(bar);
        auto button=[bar](string text,std::function<void()> fn){auto b=new brls::Button();b->setText(text);b->setMarginRight(12);b->registerClickAction([fn,b](auto*){b->playClickAnimation(false,true,true);fn();return true;});bar->addView(b);return b;};
        button("刷新",[this]{load(index);});
        accountButton=button("扫码登录",[this]{accountMenu();});
        button("搜索节目",[this]{
            brls::Application::getImeManager()->openForText([this](const string& keyword){
                search(keyword);
            },"搜索芒果 TV","输入节目名称",128,"",0);
        });
        button("搜索历史",[this]{
            auto history=ProgramConfig::instance().getHistoryList();
            if(history.empty()){alert("暂无搜索历史");return;}
            auto options=history;options.push_back("清空搜索历史");
            BaseDropdown::text("搜索历史",options,[this,history](int i){
                if(i<0) return;
                if(size_t(i)<history.size()){search(history[i]);return;}
                auto d=new brls::Dialog("清空全部搜索历史？");
                d->addButton("取消",[]{});
                d->addButton("清空",[]{ProgramConfig::instance().setHistory({});});d->open();
            });
        });
        auto body=new brls::Box(brls::Axis::ROW);body->setGrow(1);root->addView(body);
        auto rail=new brls::ScrollingFrame();rail->setWidth(168);body->addView(rail);
        channelList=new brls::Box(brls::Axis::COLUMN);rail->setContentView(channelList);
        grid=new RecyclingGrid();grid->setGrow(1);grid->setPadding(8,10,0,20);
        grid->spanCount=3;grid->applyXMLAttribute("itemSpace","20");grid->applyXMLAttribute("itemHeight","196");
        grid->registerCell("Card",[]{return RecyclingGridItemPGCVideoCard::create(false);});body->addView(grid);
        return root;
    }
    void willAppear(bool reset=false) override{
        brls::Activity::willAppear(reset);
        if(accountButton) updateAccount();
    }
    void onContentAvailable() override{
        updateAccount();
        if(!legacyChecked && mangoAccount::read().empty() && std::ifstream(mangoAccount::legacy)){
            legacyChecked=true;
            try{
                auto r=web.api("https://nuc.api.mgtv.com/user/get_login_user?needVipIcon=1");
                if(r.value("code",0)==200 && r.at("data").is_object()){
                    mangoAccount::save(web.c.get(),r.at("data"));updateAccount();
                }
            }catch(const std::exception&){log("旧会话资料暂未恢复");}
        }
        auto settings=[](brls::View*){Intent::openSetting();return true;};
        registerAction("设置",brls::BUTTON_START,settings);
        registerAction("设置",brls::BUTTON_BACK,settings);
        registerAction("返回首页",brls::BUTTON_B,[this](brls::View*){
            if(index!=0){load(0);brls::Application::giveFocus(channelList->getChildren().front());}
            else{
                auto dialog=new brls::Dialog("退出芒果 TV？");dialog->addButton("取消",[]{});
                dialog->addButton("退出",[]{brls::Application::quit();});dialog->open();
            }
            return true;
        });
        load(0);
    }
};
}
