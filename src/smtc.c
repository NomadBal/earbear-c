/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <inspectable.h>
#include <hstring.h>
#include <windows.foundation.h>
#include <windows.media.h>
#include <systemmediatransportcontrolsinterop.h>
#include "log.h"
#include "smtc.h"

typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControls Smtc;
typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControlsButtonPressedEventArgs Args;
typedef __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CSystemMediaTransportControlsButtonPressedEventArgs Handler;

static HRESULT (WINAPI *p_create)(PCWSTR, UINT32, HSTRING *);
static HRESULT (WINAPI *p_delete)(HSTRING);
static HRESULT (WINAPI *p_factory)(HSTRING, REFIID, void **);

static Smtc *g_smtc;
static EventRegistrationToken g_token;
static HWND g_hwnd;
static LONG g_refs;
static int g_last = -1;

/* ---- the event handler: a small COM object ---- */
static HRESULT STDMETHODCALLTYPE h_qi(Handler *This, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID___FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CSystemMediaTransportControlsButtonPressedEventArgs)) {
        *out = This;
        InterlockedIncrement(&g_refs);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE h_addref(Handler *This) { (void)This; return (ULONG)InterlockedIncrement(&g_refs); }
static ULONG STDMETHODCALLTYPE h_release(Handler *This) { (void)This; return (ULONG)InterlockedDecrement(&g_refs); }

static HRESULT STDMETHODCALLTYPE h_invoke(Handler *This, Smtc *sender, Args *args)
{
    enum __x_ABI_CWindows_CMedia_CSystemMediaTransportControlsButton b = (enum __x_ABI_CWindows_CMedia_CSystemMediaTransportControlsButton)99;
    int code = EB_SMTC_OTHER;
    (void)This; (void)sender;
    if (args && SUCCEEDED(__x_ABI_CWindows_CMedia_CISystemMediaTransportControlsButtonPressedEventArgs_get_Button(args, &b))) {
        if (b == SystemMediaTransportControlsButton_Play) code = EB_SMTC_PLAY;
        else if (b == SystemMediaTransportControlsButton_Pause) code = EB_SMTC_PAUSE;
        else if (b == SystemMediaTransportControlsButton_Stop) code = EB_SMTC_STOP;
    }
    eb_log("media session: button %d (0 play, 1 pause, 2 stop, 3 other)", code);
    PostMessageW(g_hwnd, EB_WM_SMTC, (WPARAM)code, 0);
    return S_OK;
}

static struct __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CSystemMediaTransportControlsButtonPressedEventArgsVtbl H_VT = {
    h_qi, h_addref, h_release, h_invoke
};
static Handler g_handler = {&H_VT};

/* ---- start / state ---- */
long eb_smtc_start(HWND hwnd)
{
    HMODULE combase = LoadLibraryW(L"combase.dll");
    HSTRING cls = NULL;
    ISystemMediaTransportControlsInterop *interop = NULL;
    HRESULT hr;
    const WCHAR *name = L"Windows.Media.SystemMediaTransportControls";
    if (g_smtc)
        return 0;
    if (!combase) {
        eb_log("media session: combase.dll not available");
        return (long)E_FAIL;
    }
    *(void **)&p_create = (void *)GetProcAddress(combase, "WindowsCreateString");
    *(void **)&p_delete = (void *)GetProcAddress(combase, "WindowsDeleteString");
    *(void **)&p_factory = (void *)GetProcAddress(combase, "RoGetActivationFactory");
    if (!p_create || !p_delete || !p_factory) {
        eb_log("media session: WinRT is not available on this Windows");
        return (long)E_FAIL;
    }
    g_hwnd = hwnd;
    hr = p_create(name, (UINT32)lstrlenW(name), &cls);
    if (FAILED(hr))
        return (long)hr;
    hr = p_factory(cls, &IID_ISystemMediaTransportControlsInterop, (void **)&interop);
    p_delete(cls);
    if (FAILED(hr) || !interop) {
        eb_log("media session: activation factory failed, HRESULT 0x%08lx", (unsigned long)hr);
        return (long)hr;
    }
    hr = ISystemMediaTransportControlsInterop_GetForWindow(interop, hwnd, &IID___x_ABI_CWindows_CMedia_CISystemMediaTransportControls, (void **)&g_smtc);
    ISystemMediaTransportControlsInterop_Release(interop);
    if (FAILED(hr) || !g_smtc) {
        g_smtc = NULL;
        eb_log("media session: GetForWindow failed, HRESULT 0x%08lx", (unsigned long)hr);
        return (long)hr;
    }
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_IsEnabled(g_smtc, TRUE);
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_IsPlayEnabled(g_smtc, TRUE);
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_IsPauseEnabled(g_smtc, TRUE);
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_IsStopEnabled(g_smtc, TRUE);
    hr = __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_add_ButtonPressed(g_smtc, &g_handler, &g_token);
    if (FAILED(hr)) {
        eb_log("media session: add_ButtonPressed failed, HRESULT 0x%08lx", (unsigned long)hr);
        __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_Release(g_smtc);
        g_smtc = NULL;
        return (long)hr;
    }
    eb_log("media session registered");
    return 0;
}

void eb_smtc_set_playing(int playing)
{
    if (!g_smtc || playing == g_last)
        return;
    g_last = playing;
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_PlaybackStatus(g_smtc, playing ? MediaPlaybackStatus_Playing : MediaPlaybackStatus_Paused);
}

void eb_smtc_stop(void)
{
    if (!g_smtc)
        return;
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_remove_ButtonPressed(g_smtc, g_token);
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_put_IsEnabled(g_smtc, FALSE);
    __x_ABI_CWindows_CMedia_CISystemMediaTransportControls_Release(g_smtc);
    g_smtc = NULL;
    g_last = -1;
}

int eb_smtc_active(void) { return g_smtc != NULL; }
