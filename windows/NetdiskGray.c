/* 4T影音工作室 | Windows 10/11 x64. Build as a Unicode GUI program.
   Only the tray worker owns the shade. The listener never launches or closes Baidu. */
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define COBJMACROS
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <strsafe.h>
#include <stdlib.h>
#include "policy.h"

#define APP L"网盘中性灰"
#define TITLE L"网盘中性灰  ·  4T影音工作室  V003"
#define PREF L"Software\\4T Studio\\NetdiskGray"
#define WATCH L"FourTStudio.NetdiskGray.Listener.1"
#define WORK L"FourTStudio.NetdiskGray.Worker.1"
#define FILTER L"FourTStudio.NetdiskGray.Layer.1"
#define MSG_TRAY (WM_APP+21)
#define MSG_CONFIG (WM_APP+22)
#define MSG_REFRESH (WM_APP+23)
#define MSG_RESUME (WM_APP+24)
#define TRACKED L"FourTStudio.NetdiskGray.TargetPid"
static int quitStatus;
static ULONGLONG nextLookup;
static void CALLBACK changed(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD);
#define ELEM(a) (sizeof(a)/sizeof((a)[0]))
enum { SET_LOGIN=201, THIS_TIME, STOP_ALL, DIAGNOSE, PAUSE, SETTINGS, QUIT_SHADE };
static HINSTANCE inst;
static WCHAR exe[MAX_PATH];
static HWND control,shade,pinned;
static BOOL worker,paused,dialogOpen,updateQueued,menuOpen,notified;
static HANDLE disk,child,listenerProcess;
static DWORD diskPid;
static UINT taskbarMsg;
static int level=160;
static ULONGLONG retryAt;
static HWINEVENTHOOK movementHook,focusHook;
static HICON icons[2];
static HWND screenTarget;
static BOOL startupCOM;
static void syncWorker(void);
static void scan(BOOL resume);
static void settings(void);
static BOOL createLayer(void);

static void warn(HWND parent, LPCWSTR text) {
    MessageBoxW(parent,text,TITLE,MB_OK|MB_ICONWARNING|MB_SETFOREGROUND);
}
static DWORD windowPid(HWND w) {
    DWORD p=0;
    GetWindowThreadProcessId(w,&p);
    return p;
}
static BOOL alive(HANDLE h) {
    return h && WaitForSingleObject(h,0)==WAIT_TIMEOUT;
}
static void drop(HANDLE *h) {
    if(*h) CloseHandle(*h);
    *h=NULL;
}
static int readLevel(void) {
    DWORD value=160,n=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,PREF,L"Brightness",RRF_RT_REG_DWORD,NULL,&value,&n)!=ERROR_SUCCESS)
        return 160;
    return level_or_default((int)value);
}
static LPCWSTR levelName(void) {
    return level==192?L"浅灰":level==128?L"深灰":L"中性灰";
}

/* Explicit user opt-in. Only modify our own named shortcut inside the user's Startup folder. */
static BOOL shortcutPath(WCHAR *buf) {
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_STARTUP,NULL,SHGFP_TYPE_CURRENT,buf))) return FALSE;
    return SUCCEEDED(StringCchCatW(buf,MAX_PATH,L"\\4T Studio - 网盘中性灰.lnk"));
}
static int loginState(void) {
    WCHAR path[MAX_PATH],target[MAX_PATH],args[128];
    if(!startupCOM || !shortcutPath(path)) return -1;
    if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES)
        return GetLastError()==ERROR_FILE_NOT_FOUND?0:-1;
    IShellLinkW *sl=NULL;
    IPersistFile *pf=NULL;
    int state=-1;
    if(SUCCEEDED(CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,
                                  &IID_IShellLinkW,(void **)&sl))){
        if(SUCCEEDED(IShellLinkW_QueryInterface(sl,&IID_IPersistFile,(void **)&pf))) {
            if(SUCCEEDED(IPersistFile_Load(pf,path,STGM_READ)) &&
               IShellLinkW_GetPath(sl,target,MAX_PATH,NULL,SLGP_RAWPATH)==S_OK &&
               SUCCEEDED(IShellLinkW_GetArguments(sl,args,ELEM(args))) &&
               !_wcsicmp(target,exe) && !wcscmp(args,L"--watch")) state=1;
            IPersistFile_Release(pf);
        }
        IShellLinkW_Release(sl);
    }
    return state;
}
static BOOL setLogin(BOOL enable) {
    WCHAR path[MAX_PATH];
    int state=loginState();
    if(state<0 || !shortcutPath(path)) return FALSE;
    if(state==enable) return TRUE;
    if(!enable) return DeleteFileW(path);
    IShellLinkW *sl=NULL;
    IPersistFile *pf=NULL;
    BOOL ok=FALSE;
    if(SUCCEEDED(CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,
                                  &IID_IShellLinkW,(void **)&sl))) {
        if(SUCCEEDED(IShellLinkW_SetPath(sl,exe)) &&
           SUCCEEDED(IShellLinkW_SetArguments(sl,L"--watch")) &&
           SUCCEEDED(IShellLinkW_SetDescription(sl,L"4T影音工作室 · 随百度网盘自动开启和关闭灰底")) &&
           SUCCEEDED(IShellLinkW_QueryInterface(sl,&IID_IPersistFile,(void **)&pf))) {
            ok=SUCCEEDED(IPersistFile_Save(pf,path,TRUE));
            IPersistFile_Release(pf);
        }
        IShellLinkW_Release(sl);
    }
    return ok && loginState()==1;
}

/* Limit the query to the executable name of a candidate window in this desktop session. */
static int diskKind(HANDLE h) {
    WCHAR path[1024];
    DWORD n=ELEM(path);
    if(!h || !QueryFullProcessImageNameW(h,0,path,&n)) return 0;
    const WCHAR *p=wcsrchr(path,L'\\');
    p=p?p+1:path;
    if(!_wcsicmp(p,L"BaiduNetdisk.exe") || !_wcsicmp(p,L"BaiduYunGuanjia.exe")) return 1;
    // Newer clients (8.11.7) render their main UI inside a Unite process.
    // Apply the same title check as for Host: never shade an arbitrary helper window.
    if(!_wcsicmp(p,L"BaiduNetdiskUnite.exe")) return 3;
    return !_wcsicmp(p,L"BaiduNetdiskHost.exe") ? 2 : 0;
}
static HANDLE openDisk(DWORD pid) {
    HANDLE h=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!diskKind(h)) drop(&h);
    return h;
}
static BOOL cloaked(HWND w) {
    DWORD v=0;
    return SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&v,sizeof(v))) && v;
}
static BOOL rectOf(HWND w,RECT *r) {
    if(FAILED(DwmGetWindowAttribute(w,DWMWA_EXTENDED_FRAME_BOUNDS,r,sizeof(*r))) &&
        !GetWindowRect(w,r)) return FALSE;
    return !IsRectEmpty(r);
}
static BOOL geometry(HWND w,RECT *r) {
    if(!w || !IsWindowVisible(w) || IsIconic(w) || cloaked(w) || !rectOf(w,r)) return FALSE;
    if(!MonitorFromRect(r,MONITOR_DEFAULTTONULL)) return FALSE;
    return window_large_enough(r->right-r->left,r->bottom-r->top,GetDpiForWindow(w));
}
typedef struct { DWORD only; HWND best; uint64_t score; } Search;
static BOOL CALLBACK candidate(HWND w,LPARAM data) {
    Search *s=(Search *)data;
    DWORD pid=windowPid(w);
    if(!pid || pid==GetCurrentProcessId() || (s->only && pid!=s->only)) return TRUE;
    if(!IsWindowVisible(w) || IsIconic(w)) return TRUE;
    LONG_PTR ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
    if(ex & (WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) return TRUE;
    RECT r;
    if(!geometry(w,&r)) return TRUE;
    HANDLE h=s->only?disk:OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!h) return TRUE;
    int kind=diskKind(h);
    if(!s->only) CloseHandle(h);
    if(!kind) return TRUE;
    WCHAR title[512]={0},cls[128]={0};
    GetWindowTextW(w,title,ELEM(title));
    GetClassNameW(w,cls,ELEM(cls));
    if(skip_dialog(title) || !_wcsicmp(cls,L"#32770") || wcsstr(cls,L"Player")) return TRUE;
    int named=branded(title);
    if(!accept_client(kind,named)) return TRUE;
    LONG_PTR style=GetWindowLongPtrW(w,GWL_STYLE);
    int resizable=!!(style & (WS_THICKFRAME|WS_MAXIMIZEBOX));
    uint64_t score=score_window(r.right-r.left,r.bottom-r.top,GetDpiForWindow(w),
                                named,resizable,GetWindow(w,GW_OWNER)!=NULL);
    score=home_score(score,kind,named,GetWindow(w,GW_OWNER)!=NULL);
    if(score>s->score) {s->score=score; s->best=w;}
    return TRUE;
}
static HWND mainWindow(DWORD only) {
    Search s={only,NULL,0};
    EnumWindows(candidate,(LPARAM)&s);
    return s.best;
}

/* Match the visible outer frame. Slide immediately above the client in Z order;
   the foreground program and independent dialogs stay above this layer. */
static LRESULT CALLBACK filterProc(HWND w,UINT msg,WPARAM a,LPARAM b) {
    switch(msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(w,&ps);
        FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(w,&ps);
        return 0;
    }
    case WM_CLOSE: return 0;
    }
    return DefWindowProcW(w,msg,a,b);
}
static void hideShade(void) {
    if(shade && IsWindowVisible(shade)) ShowWindow(shade,SW_HIDE);
    screenTarget=NULL;
}
static BOOL isTop(HWND w) {
    return !!(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOPMOST);
}
static void alignShade(HWND target,RECT r) {
    HWND before=GetWindow(target,GW_HWNDPREV);
    BOOL top=isTop(target);
    BOOL shown=IsWindowVisible(shade);
    BOOL ordered=before==shade && top==isTop(shade);
    RECT old;
    BOOL same=GetWindowRect(shade,&old) && EqualRect(&old,&r);
    if(ordered && same && shown && screenTarget==target) return;
    UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
    if(!shown) flags|=SWP_SHOWWINDOW;
    if(same) flags|=SWP_NOMOVE|SWP_NOSIZE;
    if(ordered) flags|=SWP_NOZORDER;
    if(before==shade) before=GetWindow(shade,GW_HWNDPREV);
    if(top!=isTop(shade)) {
        SetWindowPos(shade,top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
                     SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE|SWP_NOOWNERZORDER);
    }
    if(!before || isTop(before)!=top) before=top?HWND_TOPMOST:HWND_TOP;
    if(!SetWindowPos(shade,before,r.left,r.top,r.right-r.left,r.bottom-r.top,flags)) {
        hideShade();
        return;
    }
    screenTarget=target;
}
/* The PID passed by the launcher is a hint. The actual UI can appear later
   in a second process while the first one lives on as a tray application. */
static void watchMovement(void) {
    if(movementHook) UnhookWinEvent(movementHook);
    movementHook=NULL;
    if(!diskPid) return;
    movementHook=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,
                     NULL,changed,diskPid,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if(control) SetPropW(control,TRACKED,(HANDLE)(ULONG_PTR)diskPid);
}
static BOOL refreshTarget(void) {
    HWND found=mainWindow(0);
    if(!found) { pinned=NULL; return FALSE; }
    DWORD pid=windowPid(found);
    if(!pid) {pinned=NULL; return FALSE;}
    if(pid!=diskPid || !alive(disk)) {
        HANDLE h=openDisk(pid);
        if(!alive(h) || windowPid(found)!=pid) {drop(&h);pinned=NULL;return FALSE;}
        drop(&disk);
        disk=h;
        diskPid=pid;
        if(worker) watchMovement();
    }
    pinned=found;
    return TRUE;
}
static void syncWorker(void) {
    /* The original listener can disappear before this window is ready.
       Refresh the disk even while paused so it can hand off to Unite. */
    ULONGLONG now=GetTickCount64();
    if(alive(listenerProcess) && (now>=nextLookup || !alive(disk) ||
       (pinned && (!IsWindow(pinned) || windowPid(pinned)!=diskPid)))) {
        nextLookup=now+750;
        refreshTarget();
    }
    enum ShadeAction action=shade_action(alive(listenerProcess),alive(disk),paused);
    RECT r;
    if(action!=SHOW_SHADE || !geometry(pinned,&r)) {
        hideShade();
        if(action==EXIT_SHADE) PostMessageW(control,WM_CLOSE,0,0);
        return;
    }
    alignShade(pinned,r);
}

static void tray(DWORD op) {
    NOTIFYICONDATAW ni={0};
    ni.cbSize=sizeof(ni); ni.hWnd=control; ni.uID=1;
    ni.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE; ni.uCallbackMessage=MSG_TRAY;
    ni.hIcon=icons[paused?1:0];
    StringCchPrintfW(ni.szTip,ELEM(ni.szTip),L"网盘中性灰  ·  %ls\n左键选档，右键切换原色",
                     paused?L"已暂停":levelName());
    BOOL ok=Shell_NotifyIconW(op,&ni);
    if(op==NIM_DELETE) notified=FALSE;
    else if(op==NIM_MODIFY && !ok) notified=FALSE;
    else if(ok) notified=TRUE;
}
static void choose(int action) {
    if(action==SETTINGS) {
        HWND listener=FindWindowW(WATCH,NULL);
        if(listener) {
            AllowSetForegroundWindow(windowPid(listener));
            PostMessageW(listener,MSG_CONFIG,0,0);
        }
        return;
    }
    if(action==QUIT_SHADE) {
        /* Let the listener read TRACKED before we destroy the window, even
           when the user exits immediately after a process handover. */
        HWND listener=FindWindowW(WATCH,NULL);
        if(listener && alive(listenerProcess) && windowPid(listener)==GetProcessId(listenerProcess))
            SendMessageTimeoutW(listener,MSG_REFRESH,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,300,NULL);
        quitStatus=USER_STOP;
        PostMessageW(control,WM_CLOSE,0,0);
        return;
    }
    if(action==PAUSE) paused=!paused;
    else if(action==192 || action==160 || action==128) {
        level=action; paused=FALSE;
        DWORD v=(DWORD)level;
        RegSetKeyValueW(HKEY_CURRENT_USER,PREF,L"Brightness",REG_DWORD,&v,sizeof(v));
    } else return;
    SetLayeredWindowAttributes(shade,0,(BYTE)gray_opacity(level),LWA_ALPHA);
    tray(NIM_MODIFY); syncWorker();
}
static void popup(void) {
    if(menuOpen) return;
    menuOpen=TRUE;
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING|MF_GRAYED,0,TITLE);
    AppendMenuW(m,MF_STRING|MF_GRAYED,0,paused?L"已暂停，显示原色":
                (screenTarget?L"已覆盖网盘主窗口":L"等待网盘主窗口显示"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,192,L"浅灰\t#C0C0C0");
    AppendMenuW(m,MF_STRING,160,L"中性灰\t#A0A0A0");
    AppendMenuW(m,MF_STRING,128,L"深灰\t#808080");
    if(!paused) CheckMenuRadioItem(m,3,5,level==192?3:level==160?4:5,MF_BYPOSITION);
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,PAUSE,paused?L"恢复灰底\t右键":L"暂停，查看原色\t右键");
    AppendMenuW(m,MF_STRING,SETTINGS,L"联动设置…");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,QUIT_SHADE,L"本次退出，网盘重开时恢复");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(control);
    int id=(int)TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY|TPM_BOTTOMALIGN,
                               pt.x,pt.y,0,control,NULL);
    PostMessageW(control,WM_NULL,0,0);
    DestroyMenu(m);
    menuOpen=FALSE;
    if(id) choose(id);
}
static BOOL startWorker(DWORD pid) {
    STARTUPINFOW si={0}; si.cb=sizeof(si);
    PROCESS_INFORMATION pi={0};
    WCHAR cmd[2*MAX_PATH];
    if(FAILED(StringCchPrintfW(cmd,ELEM(cmd),L"\"%ls\" --shade %lu %lu",exe,
                              (unsigned long)pid,(unsigned long)GetCurrentProcessId()))) return FALSE;
    if(!CreateProcessW(exe,cmd,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)) return FALSE;
    CloseHandle(pi.hThread);
    child=pi.hProcess;
    return TRUE;
}

/* Keep an explicit tray exit in effect until this client exits. All other
   worker exits release the stale binding so a new window can be found. */
static BOOL listening,reportedFailure;
static void scan(BOOL resume) {
    if(!listening) return;
    if(child && !alive(child)) {
        DWORD code=0;
        BOOL known=GetExitCodeProcess(child,&code);
        enum AfterExit action=worker_exit(known,code);
        if(action!=KEEP_DISK) {
            drop(&disk);diskPid=0;
            if(action==RETRY_LATER) retryAt=GetTickCount64()+5000;
        }
        drop(&child);
    }
    if(child) {
        HWND w=FindWindowW(WORK,NULL);
        if(w && windowPid(w)==GetProcessId(child)) {
            DWORD tracked=(DWORD)(ULONG_PTR)GetPropW(w,TRACKED);
            if(tracked && (tracked!=diskPid || !alive(disk))) {
                HANDLE h=openDisk(tracked);
                if(alive(h)) {drop(&disk);disk=h;diskPid=tracked;}
                else drop(&h);
            }
            if(resume) PostMessageW(w,MSG_RESUME,0,0);
        }
        return;
    }
    if(resume || !alive(disk)) {drop(&disk);diskPid=0;}
    BOOL retryWait=GetTickCount64()<retryAt;
    HWND target=(!disk && !child && (!retryWait || resume))?mainWindow(0):NULL;
    enum Next next=next_action(disk!=NULL,child!=NULL,resume,disk!=NULL || target!=NULL,retryWait);
    if(next!=START_SHADE) return;
    if(!disk) {
        diskPid=windowPid(target);
        disk=openDisk(diskPid);
        if(!disk) return;
    }
    if(!startWorker(diskPid)) {
        drop(&disk);retryAt=GetTickCount64()+5000;
        if(!reportedFailure) {
            reportedFailure=TRUE;
            warn(control,L"没有启动灰底。请确认已完整解压，并且程序仍在原位置。");
        }
    } else reportedFailure=FALSE;
}
static void stopChild(void) {
    if(!alive(child)) return;
    HWND w=FindWindowW(WORK,NULL);
    if(w && windowPid(w)==GetProcessId(child)) PostMessageW(w,WM_CLOSE,0,0);
}
#include "selftest.inc"
static void settings(void) {
    if(dialogOpen) { HWND dlg=GetLastActivePopup(control); if(dlg!=control) SetForegroundWindow(dlg); return; }
    dialogOpen=TRUE;
again: ;
    BOOL running=listening;
    int autoMode=loginState();
    TASKDIALOG_BUTTON buttons[5];
    int n=0;
    if(autoMode==0)
        buttons[n++]=(TASKDIALOG_BUTTON){SET_LOGIN,
            L"开启登录联动\n在当前用户的启动文件夹添加快捷方式。请保留此程序的位置。"};
    buttons[n++]=(TASKDIALOG_BUTTON){THIS_TIME,running?
        L"继续联动\n如果刚刚退出了灰底，在这里重新开启。":
        L"仅本次运行\n保持待命到退出或注销，不修改登录设置。"};
    if(autoMode==1)
        buttons[n++]=(TASKDIALOG_BUTTON){SET_LOGIN,
            L"取消登录联动并停止\n移除本程序的启动快捷方式，立即恢复原色。"};
    if(running)
        buttons[n++]=(TASKDIALOG_BUTTON){STOP_ALL,L"停止本次联动并退出\n恢复原色，保留登录设置。"};
    buttons[n++]=(TASKDIALOG_BUTTON){DIAGNOSE,L"检查联动\n检查三档灰度、鼠标穿透配置和网盘窗口识别。"};
    TASKDIALOGCONFIG cfg={0};
    cfg.cbSize=sizeof(cfg);cfg.hwndParent=control;cfg.hInstance=inst;
    cfg.dwFlags=TDF_USE_COMMAND_LINKS|TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT;
    cfg.pszWindowTitle=TITLE;
    cfg.pszMainIcon=MAKEINTRESOURCEW(101);
    cfg.pszMainInstruction=!running?L"让灰底跟着百度网盘开关":
        (alive(child)?L"正在与百度网盘联动":L"联动程序正在待命");
    cfg.pszContent=L"打开网盘主窗口时自动调暗，彻底退出网盘时恢复原色。\n"
                   L"托盘图标左键选灰度，右键暂停。再次双击程序可管理联动。";
    cfg.pszFooter=autoMode==1?L"已添加登录快捷方式  ·  不会主动打开网盘":
                  autoMode==0?L"尚未添加登录快捷方式  ·  默认中性灰":
                  L"无法确认启动快捷方式，或它指向另一份程序。现有文件将保留。";
    cfg.cButtons=n;cfg.pButtons=buttons;
    cfg.nDefaultButton=THIS_TIME;
    cfg.dwCommonButtons=TDCBF_CANCEL_BUTTON;
    int action=IDCANCEL;
    HRESULT hr=TaskDialogIndirect(&cfg,&action,NULL,NULL);
    if(SUCCEEDED(hr) && action==DIAGNOSE) {diagnose();goto again;}
    dialogOpen=FALSE;
    if(FAILED(hr)) {
        if(MessageBoxW(control,L"联动设置暂时无法显示。是否仅本次运行网盘中性灰？",
                       TITLE,MB_YESNO|MB_ICONQUESTION)==IDYES) action=THIS_TIME;
    }
    if(action==SET_LOGIN) {
        if(!setLogin(autoMode==0)) {
            warn(control,L"没有更改登录设置。可再次双击程序，选择仅本次运行。");
            action=IDCANCEL;
        } else action=autoMode==1?STOP_ALL:THIS_TIME;
    }
    if(action==THIS_TIME) {
        listening=TRUE;
        scan(TRUE);
        if(!running && !alive(child))
            MessageBoxW(control,L"已进入待命。打开百度网盘主窗口后，灰底和托盘图标会自动出现。\n\n"
                         L"再次双击「网盘中性灰」可停止联动。",TITLE,MB_OK|MB_ICONINFORMATION);
    } else if(action==STOP_ALL || !running) {
        listening=FALSE;
        PostMessageW(control,WM_CLOSE,0,0);
    }
}

static void CALLBACK changed(HWINEVENTHOOK hook,DWORD event,HWND w,LONG object,LONG item,
                             DWORD tid,DWORD ms) {
    (void)hook;(void)tid;(void)ms;
    if(event==EVENT_SYSTEM_FOREGROUND && worker) nextLookup=0;
    if(!control || updateQueued) return;
    if(event!=EVENT_SYSTEM_FOREGROUND &&
       (object!=OBJID_WINDOW || item!=CHILDID_SELF || (pinned && w!=pinned))) return;
    updateQueued=PostMessageW(control,MSG_REFRESH,0,0);
}
static void finish(void) {
    if(movementHook) UnhookWinEvent(movementHook);
    if(focusHook) UnhookWinEvent(focusHook);
    if(worker) {
        RemovePropW(control,TRACKED);
        tray(NIM_DELETE);
        if(shade) DestroyWindow(shade);
    } else stopChild();
    drop(&disk); drop(&child); drop(&listenerProcess);
}
static LRESULT CALLBACK manage(HWND w,UINT msg,WPARAM a,LPARAM b) {
    if(taskbarMsg && msg==taskbarMsg && worker) {
        notified=FALSE;tray(NIM_ADD);return 0;
    }
    switch(msg) {
    case MSG_CONFIG:
        if(!worker) settings();
        return 0;
    case MSG_TRAY:
        if(worker && b==WM_RBUTTONUP) choose(PAUSE);
        if(worker && (b==WM_LBUTTONUP || b==NIN_KEYSELECT)) popup();
        return 0;
    case MSG_RESUME:
        if(worker) {
            paused=FALSE;
            nextLookup=0;
            tray(NIM_MODIFY);
            syncWorker();
        }
        return 0;
    case MSG_REFRESH:
        updateQueued=FALSE;
        if(worker) syncWorker(); else scan(FALSE);
        return 0;
    case WM_TIMER:
        if(worker) {
            if(!notified && a==2) tray(NIM_ADD);
            if(a==1) syncWorker();
        } else scan(FALSE);
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        if(worker && shade) syncWorker();
        return 0;
    case WM_CLOSE:
        if(worker && menuOpen) EndMenu();
        DestroyWindow(w);return 0;
    case WM_DESTROY:
        finish();PostQuitMessage(quitStatus);return 0;
    }
    return DefWindowProcW(w,msg,a,b);
}
static BOOL makeControl(void) {
    WNDCLASSW c={0};
    c.hInstance=inst;c.lpfnWndProc=manage;c.hIcon=icons[0];
    c.lpszClassName=worker?WORK:WATCH;
    if(!RegisterClassW(&c)) return FALSE;
    control=CreateWindowExW(WS_EX_TOOLWINDOW,c.lpszClassName,TITLE,WS_POPUP,
                            0,0,0,0,NULL,NULL,inst,NULL);
    return control!=NULL;
}
static BOOL createLayer(void) {
    WNDCLASSW c={0};
    c.hInstance=inst;c.lpfnWndProc=filterProc;c.lpszClassName=FILTER;
    c.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    if(!RegisterClassW(&c) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return FALSE;
    shade=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
                  FILTER,L"百度网盘 · 中性灰",WS_POPUP,0,0,0,0,NULL,NULL,inst,NULL);
    return shade!=NULL;
}
static BOOL makeShade(void) {
    if(!createLayer()) return FALSE;
    level=readLevel();
    if(!SetLayeredWindowAttributes(shade,0,(BYTE)gray_opacity(level),LWA_ALPHA)) return FALSE;
    taskbarMsg=RegisterWindowMessageW(L"TaskbarCreated");
    tray(NIM_ADD);
    watchMovement();
    SetTimer(control,1,115,NULL);
    SetTimer(control,2,3000,NULL);
    syncWorker();
    return TRUE;
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE prev,PWSTR cmd,int show) {
    (void)prev;(void)show;
    inst=h;
    DWORD length=GetModuleFileNameW(NULL,exe,MAX_PATH);
    if(!length || length>=MAX_PATH-1) {warn(NULL,L"请解压到路径较短的目录再启动。");return 2;}
    worker=!wcsncmp(cmd,L"--shade ",8);
    BOOL autoLaunch=!wcscmp(cmd,L"--watch");
    HANDLE one=CreateMutexW(NULL,FALSE,worker?L"Local\\" WORK:L"Local\\" WATCH);
    if(!one) return 3;
    if(GetLastError()==ERROR_ALREADY_EXISTS) {
        if(!worker && !autoLaunch) {
            HWND other=FindWindowW(WATCH,NULL);
            if(other) {AllowSetForegroundWindow(windowPid(other));PostMessageW(other,MSG_CONFIG,0,0);}
            else warn(NULL,L"联动程序正在启动，请稍后再试。");
        }
        CloseHandle(one);return 0;
    }
    if(worker) {
        WCHAR *end=NULL;
        diskPid=wcstoul(cmd+8,&end,10);
        DWORD owner=wcstoul(end,&end,10);
        if(!owner || !diskPid || *end || windowPid(FindWindowW(WATCH,NULL))!=owner) {
            CloseHandle(one);return 4;
        }
        listenerProcess=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,owner);
        disk=openDisk(diskPid);
        /* syncWorker may still find a successor to an expired launch PID. */
        if(!alive(listenerProcess)) {
            drop(&listenerProcess); drop(&disk); CloseHandle(one);return 4;
        }
    }
    startupCOM=SUCCEEDED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED));
    INITCOMMONCONTROLSEX common={sizeof(common),ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    icons[0]=LoadIconW(inst,MAKEINTRESOURCEW(101));
    icons[1]=LoadIconW(inst,MAKEINTRESOURCEW(102));
    if(!icons[0]) icons[0]=LoadIconW(NULL,IDI_APPLICATION);
    if(!icons[1]) icons[1]=icons[0];
    if(!makeControl()) {warn(NULL,L"未能启动联动窗口。");return 5;}
    focusHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,
                             NULL,changed,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if(worker) {
        if(!makeShade()) {quitStatus=6;warn(control,L"无法创建灰层，请退出后重试。");DestroyWindow(control);}
    } else {
        SetTimer(control,1,1400,NULL);
        if(autoLaunch) { listening=TRUE; scan(FALSE); }
        else PostMessageW(control,MSG_CONFIG,0,0);
    }
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(startupCOM) CoUninitialize();
    CloseHandle(one);
    return quitStatus;
}
