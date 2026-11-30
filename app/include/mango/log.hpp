#pragma once
#include <cstdio>
#include <ctime>
#include <sys/time.h>
#include <sys/stat.h>
#include <string>
namespace mango {
inline std::string logPath="sdmc:/switch/MangoTV/playback.log";
inline void useExecutableDirectory(const char* argv0){
    if(!argv0) return;
    std::string path=argv0;
    auto slash=path.rfind('/');
    if(slash!=std::string::npos && (path.rfind("sdmc:/",0)==0 || path.front()=='/'))
        logPath=path.substr(0,slash+1)+"playback.log";
}
inline void log(const std::string& message) {
    timeval tv{}; gettimeofday(&tv,nullptr);
    tm local{}; localtime_r(&tv.tv_sec,&local);
    char date[32]; strftime(date,sizeof(date),"%Y-%m-%d %H:%M:%S",&local);
    mkdir("sdmc:/switch/MangoTV",0777);
    if(auto f=fopen(logPath.c_str(),"a")){
        fprintf(f,"[%s.%03ld] %s\n",date,long(tv.tv_usec/1000),message.c_str());
        fclose(f);
    }
}
}
