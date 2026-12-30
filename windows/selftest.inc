/* This runs only on request from the settings dialog, in the listener process.
   No test window is made visible and the active Netdisk overlay is left untouched. */
static void diagnose(void) {
    HWND w=mainWindow(0);
    HWND real=FindWindowW(FILTER,NULL);
    BOOL showing=real && IsWindowVisible(real);
    BOOL ok=FALSE;
    int checks=0;
    if(createLayer()) {
        int levels[]={192,160,128};
        for(int i=0;i<3;i++) {
            BYTE a=0;
            DWORD flags=0;
            if(SetLayeredWindowAttributes(shade,0,(BYTE)gray_opacity(levels[i]),LWA_ALPHA) &&
               GetLayeredWindowAttributes(shade,NULL,&a,&flags) &&
               (flags&LWA_ALPHA) && a==255-levels[i]) checks++;
        }
        LONG_PTR required=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW;
        ok=checks==3 && (GetWindowLongPtrW(shade,GWL_EXSTYLE)&required)==required &&
           SendMessageW(shade,WM_NCHITTEST,0,0)==HTTRANSPARENT &&
           SendMessageW(shade,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE;
        DestroyWindow(shade);
        shade=NULL;
    }
    WCHAR text[640];
    LPCWSTR target=w?L"已识别可见的网盘主窗口":L"未找到可见的网盘主窗口";
    LPCWSTR state=showing?L"正在显示灰层":alive(child)?L"灰层已暂停或窗口未显示":
                   listening?L"正在待命或本次已退出灰底":L"尚未启动联动";
    LPCWSTR note=!w ? L"先打开百度网盘主界面，再点一次检查。若窗口已打开，请将它放大，确认两款程序以同一用户运行。" :
        !showing ? L"选择启动或继续联动。若已暂停，请右键单击任务栏通知区的圆形图标。" :
        L"请试一下进入文件夹、拖动窗口和切换应用，确认实际显示及鼠标操作。";
    if(w && showing) {
        RECT targetRect,overlayRect;
        if(rectOf(w,&targetRect) && GetWindowRect(real,&overlayRect) && EqualRect(&targetRect,&overlayRect))
            state=L"灰层已显示，位置与主窗口一致";
        else state=L"灰层已显示，暂未与识别的窗口对齐";
    }
    StringCchPrintfW(text,ELEM(text),
        L"本机灰层检查  ·  %ls\n网盘识别  ·  %ls\n联动状态  ·  %ls\n\n%ls\n\n"
        L"检查只验证灰度设置和鼠标穿透配置，不会截屏。",
        ok?L"三档灰度及穿透配置通过":L"未通过",target,state,note);
    MessageBoxW(control,text,TITLE,MB_OK|MB_SETFOREGROUND|(ok?MB_ICONINFORMATION:MB_ICONWARNING));
}
