#ifndef GRAY_POLICY_H
#define GRAY_POLICY_H
#include <stdint.h>
#include <wchar.h>

static inline int level_or_default(int n) {
    return (n==192 || n==160 || n==128) ? n : 160;
}

static inline int gray_opacity(int level) {
    return 255 - level_or_default(level);
}

static inline int window_large_enough(int w, int h, int dpi) {
    if (dpi < 96 || dpi > 960) dpi=96;
    return (int64_t)w*96 >= 620LL*dpi && (int64_t)h*96 >= 385LL*dpi;
}

static inline int skip_dialog(const wchar_t* s) {
    const wchar_t *exclude[]={L"播放器",L"视频播放",L"音频播放",L"预览",
        L"图片查看",L"视频窗口",L"登录百度网盘",L"百度网盘登录",
        L"百度网盘设置",L"百度网盘升级",L"百度网盘更新",L"影音播放",
        L"百度网盘传输列表",L"百度网盘悬浮窗",L"百度网盘下载助手",NULL};
    for(int i=0;exclude[i];i++)
        if(wcsstr(s,exclude[i])!=NULL) return 1;
    return 0;
}

static inline int accept_client(int kind,int named) {
    return kind==1 || ((kind==2 || kind==3) && named);
}

static inline int branded(const wchar_t* s) {
    return wcsstr(s,L"百度网盘") || wcsstr(s,L"百度云管家") ||
           wcsstr(s,L"Baidu Netdisk") || wcsstr(s,L"BaiduNetdisk");
}

/* An established top-level window wins over a larger popup. */
static inline uint64_t score_window(int w,int h,int dpi,int isMainName,int resizable,int isOwned) {
    if(!window_large_enough(w,h,dpi) || (isOwned && !isMainName)) return 0;
    if(!isMainName && !resizable) return 0;
    return (uint64_t)w*h + ((uint64_t)(!!isMainName)<<43)
                          + ((uint64_t)(!isOwned)<<42)
                          + ((uint64_t)(!!resizable)<<41);
}
enum ShadeAction { SHOW_SHADE, HIDE_SHADE, EXIT_SHADE };
static inline enum ShadeAction shade_action(int listenerAlive,int diskAlive,int paused) {
    if(!listenerAlive || !diskAlive) return EXIT_SHADE;
    return paused ? HIDE_SHADE : SHOW_SHADE;
}

/* Prefer the branded, independent Unite home over the early startup shell.
   Keep zero scores excluded even if the executable has a known name. */
static inline uint64_t home_score(uint64_t base,int kind,int named,int owned){
    return base && kind==3 && named && !owned ? base + ((uint64_t)1<<44) : base;
}

enum { USER_STOP=70 };
enum AfterExit { KEEP_DISK, FIND_AGAIN, RETRY_LATER };
static inline enum AfterExit worker_exit(int known,uint32_t code) {
    if(!known) return RETRY_LATER;
    if(code==USER_STOP) return KEEP_DISK;
    return code ? RETRY_LATER : FIND_AGAIN;
}

enum Next { WAIT_FOR_DISK, KEEP_SESSION, START_SHADE, TRY_LATER };
static inline enum Next next_action(int attached,int workerRunning,int manualWake,
                                    int found,int failedRecently) {
    if(workerRunning) return KEEP_SESSION;
    if(attached && !manualWake) return KEEP_SESSION;
    if(failedRecently && !manualWake) return TRY_LATER;
    return found ? START_SHADE : WAIT_FOR_DISK;
}
#endif
