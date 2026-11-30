# SwitchMangoTV
mgtv switch版本

基于 wiliwili 的 Nintendo Switch 芒果 TV 客户端。应用源码位于 `app/`，芒果 TV 的首页、搜索、登录和播放逻辑位于 `app/include/mango/`。界面资源位于 `resources/`，依赖源码及其许可证位于 `library/`。

在已安装项目依赖的 devkitPro Switch 环境中，于仓库根目录运行 `make`。依赖清单见 `scripts/build_switch.sh`。成功后在仓库根目录生成 `SwitchMangoTV.nro`。

项目基于 https://github.com/xfangfang/wiliwili ，保留上游许可证。第三方依赖随源码提供，以保留本项目使用的版本和修改。
