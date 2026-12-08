/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include "duck.h"
#include "log.h"

/* IAudioMeterInformation is missing from the MinGW headers: only the first method is needed (vtable slot 3). */
static const GUID IID_Meter = {0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}};
typedef struct Meter Meter;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(Meter *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(Meter *);
    ULONG (STDMETHODCALLTYPE *Release)(Meter *);
    HRESULT (STDMETHODCALLTYPE *GetPeakValue)(Meter *, float *);
} MeterVtbl;
struct Meter { const MeterVtbl *lpVtbl; };

static volatile LONG g_run, g_on, g_flag;
static HANDLE g_thread;

static int exe_name(DWORD pid, char *out, int cap)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    wchar_t buf[1024];
    DWORD n = 1024;
    const wchar_t *base;
    if (!h)
        return 0;
    if (!QueryFullProcessImageNameW(h, 0, buf, &n)) {
        CloseHandle(h);
        return 0;
    }
    CloseHandle(h);
    base = wcsrchr(buf, L'\\');
    base = base ? base + 1 : buf;
    return WideCharToMultiByte(CP_UTF8, 0, base, -1, out, cap, NULL, NULL) > 0;
}

/* highest peak (0..1) of the active sessions of the listed programs on the default output; -1 on an error */
static double other_peak(IMMDeviceEnumerator *en)
{
    IMMDevice *dev = NULL;
    IAudioSessionManager2 *mgr = NULL;
    IAudioSessionEnumerator *lst = NULL;
    int count = 0, i;
    double peak = 0.0;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev)) || !dev)
        return 0.0;
    if (FAILED(IMMDevice_Activate(dev, &IID_IAudioSessionManager2, CLSCTX_ALL, NULL, (void **)&mgr)) || !mgr) {
        IMMDevice_Release(dev);
        return -1.0;
    }
    if (FAILED(IAudioSessionManager2_GetSessionEnumerator(mgr, &lst)) || !lst || FAILED(IAudioSessionEnumerator_GetCount(lst, &count))) {
        if (lst)
            IAudioSessionEnumerator_Release(lst);
        IAudioSessionManager2_Release(mgr);
        IMMDevice_Release(dev);
        return -1.0;
    }
    for (i = 0; i < count; i++) {
        IAudioSessionControl *ctl = NULL;
        IAudioSessionControl2 *c2 = NULL;
        Meter *meter = NULL;
        AudioSessionState st = AudioSessionStateInactive;
        DWORD pid = 0;
        char name[64];
        float v = 0;
        if (FAILED(IAudioSessionEnumerator_GetSession(lst, i, &ctl)) || !ctl)
            continue;
        if (SUCCEEDED(IAudioSessionControl_GetState(ctl, &st)) && st == AudioSessionStateActive &&
            SUCCEEDED(IAudioSessionControl_QueryInterface(ctl, &IID_IAudioSessionControl2, (void **)&c2)) && c2) {
            if (SUCCEEDED(IAudioSessionControl2_GetProcessId(c2, &pid)) && pid != 0 && pid != GetCurrentProcessId() &&
                exe_name(pid, name, sizeof name) && eb_duck_app(name) &&
                SUCCEEDED(IAudioSessionControl_QueryInterface(ctl, &IID_Meter, (void **)&meter)) && meter) {
                if (SUCCEEDED(meter->lpVtbl->GetPeakValue(meter, &v)) && v > peak)
                    peak = v;
                meter->lpVtbl->Release(meter);
            }
        }
        if (c2)
            IAudioSessionControl2_Release(c2);
        IAudioSessionControl_Release(ctl);
    }
    IAudioSessionEnumerator_Release(lst);
    IAudioSessionManager2_Release(mgr);
    IMMDevice_Release(dev);
    return peak;
}

static DWORD WINAPI watcher(LPVOID arg)
{
    IMMDeviceEnumerator *en = NULL;
    double since = 0.0, last = 0.0;
    int failures = 0;
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en)))
        en = NULL;
    while (g_run && en) {
        double now = (double)GetTickCount64() / 1000.0;
        if (g_on) {
            double pk = other_peak(en);
            if (pk < 0) {
                if (++failures >= 5) {
                    eb_log("audio ducking disabled: the audio sessions cannot be read");
                    break;
                }
                InterlockedExchange(&g_flag, 0);
            } else {
                failures = 0;
                if (pk > (g_flag ? 0.003 : 0.01)) {      /* hysteresis: a quieter passage of the same sound does not let go */
                    if (since == 0.0)
                        since = now;
                    last = now;
                } else if (!g_flag || now - last >= 1.5) {
                    since = 0.0;
                }
                InterlockedExchange(&g_flag, since != 0.0 && now - since >= 0.12);
            }
        } else {
            since = 0.0;
            InterlockedExchange(&g_flag, 0);
        }
        Sleep(60);
    }
    InterlockedExchange(&g_flag, 0);
    if (en)
        IMMDeviceEnumerator_Release(en);
    CoUninitialize();
    return 0;
}

void eb_duck_start(void)
{
    if (g_thread)
        return;
    g_run = 1;
    g_thread = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
}

void eb_duck_stop(void)
{
    if (!g_thread)
        return;
    g_run = 0;
    WaitForSingleObject(g_thread, 2000);
    CloseHandle(g_thread);
    g_thread = NULL;
}

void eb_duck_enable(int on)
{
    InterlockedExchange(&g_on, on != 0);
    if (!on)
        InterlockedExchange(&g_flag, 0);
}

int eb_duck_active(void) { return g_flag != 0; }
