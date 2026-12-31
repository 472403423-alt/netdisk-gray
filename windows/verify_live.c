// Substitute a minimized state only inside this test process. Do not
// send input, resize the actual client or change the deployed overlay.
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#ifndef UNICODE
#define UNICODE
#endif
#define COBJMACROS
#include <windows.h>
static HWND fixture, fixtureShade;
static BOOL simulatedMin, requestedShow;
static BOOL fixtureIsIconic(HWND w) {
    return (fixture && w==fixture && simulatedMin) || IsIconic(w);
}
static BOOL fixtureEnum(WNDENUMPROC proc, LPARAM param) {
    if(fixture) return proc(fixture,param);
    return EnumWindows(proc,param);
}
static BOOL fixtureMove(HWND w, HWND after, int x,int y,int cx,int cy,UINT flags) {
    (void)w;(void)after;(void)x;(void)y;(void)cx;(void)cy;
    if(flags & SWP_SHOWWINDOW) requestedShow=TRUE;
    return TRUE;
}
static BOOL fixtureShow(HWND w,int n){
    (void)w;
    if(n==SW_HIDE)requestedShow=FALSE;
    return TRUE;
}
static BOOL fixtureVisible(HWND w){
    if(fixture && w==fixtureShade) return requestedShow;
    return IsWindowVisible(w);
}
#define IsWindowVisible fixtureVisible
#define IsIconic fixtureIsIconic
#define EnumWindows fixtureEnum
#define SetWindowPos fixtureMove
#define ShowWindow fixtureShow
#include "NetdiskGray.c"
#include <stdio.h>
int main(int argc,char **argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    puts("Bring the Netdisk home window to the front within 5 seconds.");
    fflush(stdout);
    Sleep(5000);
    HWND target = mainWindow(0);
    HWND layer = FindWindowW(FILTER,NULL);
    HWND watcher=FindWindowW(WATCH,NULL), worker_window=FindWindowW(WORK,NULL);
    printf("listener=%lu worker=%lu layer=%lu target=%lu\n",windowPid(watcher),windowPid(worker_window),windowPid(layer),windowPid(target));
    if(!target) {
        printf("No visible matching main window. Overlay visible=%d\n",layer && IsWindowVisible(layer));
        return 2;
    }
    HANDLE h=openDisk(windowPid(target));
    RECT a={0},b={0}; rectOf(target,&a);
    printf("kind=%d target_size=%ldx%ld DPI=%u\n",diskKind(h),a.right-a.left,a.bottom-a.top,GetDpiForWindow(target));
    drop(&h);
    // Optional dry-run using a known early Baidu process. No window is moved.
    if(argc==2) {
        DWORD oldPid=strtoul(argv[1],NULL,10);
        diskPid=oldPid;
        disk=openDisk(diskPid);
        if(!alive(disk) || diskPid==windowPid(target)) return 4;
        HWND oldWindow=mainWindow(diskPid);
        pinned=oldWindow;
        BOOL rebound=refreshTarget() && pinned==target && diskPid==windowPid(target)
                     && alive(disk) && GetProcessId(disk)==diskPid;
        printf("handover: oldPid=%lu originalVisible=%d selectedPid=%lu rebound=%d\n",
            oldPid,oldWindow!=NULL,diskPid,rebound);
        drop(&disk);
        if(!rebound) return 5;
    }
    // Exercise the actual syncWorker decision path with only the real home
    // offered to the search. The test's window output is a Boolean sink.
    inst=GetModuleHandleW(NULL);
    if(!createLayer()) return 6;
    listenerProcess=GetCurrentProcess(); // Stand in for the listener in this dry run.
    fixtureShade=shade;
    fixture=target;
    diskPid=windowPid(target);
    disk=openDisk(diskPid);
    if(!alive(disk))return 6;
    pinned=target;
    nextLookup=0;
    syncWorker();
    BOOL initial=requestedShow && screenTarget==target;
    simulatedMin=TRUE;
    syncWorker();
    BOOL hidden=!requestedShow && !screenTarget;
    nextLookup=0;syncWorker();
    BOOL detached=!pinned && !requestedShow;
    simulatedMin=FALSE;
    nextLookup=0;syncWorker();
    BOOL restored=requestedShow && screenTarget==target && pinned==target;
    paused=TRUE;
    nextLookup=0;syncWorker();
    BOOL stayedPaused=!requestedShow && !screenTarget;
    paused=FALSE;
    drop(&disk);diskPid=0;
    syncWorker();
    BOOL replaced=requestedShow && pinned==target && diskPid==windowPid(target);
    printf("Simulated states: initial=%d hidden=%d detached=%d restored=%d pause=%d missing_handle_recovered=%d\n",
           initial,hidden,detached,restored,stayedPaused,replaced);
    listenerProcess=NULL;
    drop(&disk);fixture=NULL;
    DestroyWindow(shade);shade=NULL;fixtureShade=NULL;
    if(!initial || !hidden || !detached || !restored || !stayedPaused || !replaced) return 6;
    DWORD tracked=(DWORD)(ULONG_PTR)GetPropW(worker_window,TRACKED);
    printf("worker trackedPid=%lu, expected=%lu\n",tracked,windowPid(target));
    if(!layer) return 3;
    GetWindowRect(layer,&b);
    BYTE opacity=0; DWORD flags=0;
    BOOL read=GetLayeredWindowAttributes(layer,NULL,&opacity,&flags);
    LONG_PTR ex=GetWindowLongPtrW(layer,GWL_EXSTYLE);
    LONG_PTR req=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE;
    BOOL match=EqualRect(&a,&b),order=GetWindow(target,GW_HWNDPREV)==layer;
    printf("layer_size=%ldx%ld shown=%d aligned=%d above_target=%d alpha=%d expected=%d clickthrough_style=%d\n",
        b.right-b.left,b.bottom-b.top,IsWindowVisible(layer),match,order,opacity,gray_opacity(readLevel()),(ex&req)==req);
    BOOL ok=tracked==windowPid(target) && read && (flags&LWA_ALPHA) && opacity==gray_opacity(readLevel()) && IsWindowVisible(layer) && match && order && (ex&req)==req && windowPid(layer)==windowPid(worker_window);
    unsigned count=0,clients=0,blocked=0,others=0;
    for (int row=1;row<5;row++) for (int col=1;col<6;col++) {
        POINT pt={a.left+col*(a.right-a.left)/6,a.top+row*(a.bottom-a.top)/5};
        HWND hit=WindowFromPoint(pt);
        if(!hit)continue;
        count++;
        if(hit==layer) blocked++;
        else if(GetAncestor(hit,GA_ROOT)==target || windowPid(hit)==windowPid(target)) clients++;
        else others++;
    }
    printf("hit_test: %u tested, %u client, %u shade, %u other. netdiskForeground=%d\n",count,clients,blocked,others,GetForegroundWindow()==target);
    BOOL attached=ok;
    printf("attachment=%s\n",attached?"PASS":"FAIL");
    if(blocked || clients!=20)ok=FALSE;
    inst=GetModuleHandleW(NULL);
    int alphas=0;
    if(createLayer()){
        for(int lv=128;lv<=192;lv+=32){
            BYTE alpha=0; DWORD attr=0;
            if(SetLayeredWindowAttributes(shade,0,(BYTE)gray_opacity(lv),LWA_ALPHA)&&GetLayeredWindowAttributes(shade,NULL,&alpha,&attr)&&(attr&LWA_ALPHA)&&alpha==255-lv)alphas++;
        }
        BOOL transparent=SendMessageW(shade,WM_NCHITTEST,0,0)==HTTRANSPARENT && SendMessageW(shade,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE;
        printf("independent hidden layer: %d/3 levels, hit_transparent_and_noactivate=%d\n",alphas,transparent);
        if(alphas!=3 || !transparent)ok=FALSE;
        DestroyWindow(shade);
    }else ok=FALSE;
    printf("%s\n",ok?"PASS":"NOT READY");
    return ok?0:1;
}
