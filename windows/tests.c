#include <assert.h>
#include <stdio.h>
#include "policy.h"

int main(void) {
    assert(gray_opacity(192)==63 && gray_opacity(160)==95 && gray_opacity(128)==127);
    assert(level_or_default(0)==160 && level_or_default(220)==160);
    assert(!window_large_enough(619,700,96));
    assert(window_large_enough(620,385,96));
    assert(!window_large_enough(929,580,144));
    assert(window_large_enough(930,578,144));
    assert(window_large_enough(1240,770,192));
    assert(!window_large_enough(1240,768,192));
    assert(skip_dialog(L"百度网盘播放器") && skip_dialog(L"文件预览 - 百度网盘"));
    assert(skip_dialog(L"百度网盘登录") && skip_dialog(L"百度网盘传输列表"));
    assert(!skip_dialog(L"全部文件 - 百度网盘"));
    assert(accept_client(2,branded(L"百度网盘")));
    assert(!accept_client(2,branded(L"独立工具窗口")));
    assert(!accept_client(0,branded(L"百度网盘")));
    assert(accept_client(1,0));
    assert(accept_client(3,1) && !accept_client(3,0));
    uint64_t old=score_window(1920,1080,96,1,1,0);
    uint64_t home=score_window(1379,1020,120,1,1,0);
    assert(home_score(home,3,1,0)>home_score(old,1,1,0));
    assert(home_score(home,3,1,1)==home);
    assert(home_score(0,3,1,0)==0);
    assert(home_score(home,3,0,0)==home);
    assert(home_score(home,2,1,0)==home);
    assert(worker_exit(1,USER_STOP)==KEEP_DISK);
    assert(worker_exit(1,0)==FIND_AGAIN);
    assert(worker_exit(1,6)==RETRY_LATER);
    assert(worker_exit(0,USER_STOP)==RETRY_LATER);
    assert(branded(L"百度网盘") && branded(L"个人空间 - Baidu Netdisk"));
    assert(!branded(L"单独的窗口"));
    assert(score_window(1280,800,96,1,0,0)>score_window(2560,1440,96,0,1,0));
    assert(score_window(850,600,96,1,0,0)>score_window(2048,1024,96,1,1,1));
    assert(!score_window(1200,800,96,0,1,1));
    assert(!score_window(450,300,96,1,1,0));
    assert(next_action(0,0,0,0,0)==WAIT_FOR_DISK);
    assert(next_action(0,0,0,1,0)==START_SHADE);
    assert(next_action(1,1,0,1,0)==KEEP_SESSION);
    assert(next_action(1,0,0,1,0)==KEEP_SESSION);
    assert(next_action(1,0,1,1,0)==START_SHADE);
    assert(next_action(0,1,0,1,0)==KEEP_SESSION);
    assert(next_action(0,0,0,1,1)==TRY_LATER);
    assert(next_action(0,0,1,1,1)==START_SHADE);
    assert(shade_action(1,1,0)==SHOW_SHADE);
    assert(shade_action(1,1,1)==HIDE_SHADE);
    for(int paused=0;paused<=1;paused++) {
        assert(shade_action(0,1,paused)==EXIT_SHADE);
        assert(shade_action(1,0,paused)==EXIT_SHADE);
        assert(shade_action(0,0,paused)==EXIT_SHADE);
    }
    puts("PASS: opacity, DPI thresholds, window filters, scoring, session transitions, worker shutdown");
    return 0;
}
