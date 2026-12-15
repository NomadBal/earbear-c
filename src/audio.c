/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <string.h>
#include "audio.h"
#include "log.h"

#define RATE 44100
#define DEPTH 6                 /* blocks kept ready: 6 x 46 ms */
#define SAFE_AFTER_CHANGE_MS 4000

struct eb_audio {
    eb_engine *engine;
    CRITICAL_SECTION cs_engine, cs_params, cs_fifo, cs_name;
    eb_engine_params params;
    float fifo[DEPTH][EB_HOP * 2];
    int fifo_head, fifo_count, cur_pos;      /* cur_pos: frame position inside the block at the head */
    volatile LONG run, pause_on_change;
    HANDLE producer, renderer, dev_event;    /* dev_event: set by the device notifications */
    eb_audio_notify notify;
    void *ctx;
    DWORD safe_until;                        /* GetTickCount value until which rises are slow */
    wchar_t dev_name[128];
    int fails;                               /* consecutive failed attempts to open a device */
    int engine_rate;
    float *shot;                             /* a short notification sound mixed over the stream (the timer's ding), at the stream rate */
    size_t shot_n, shot_pos;
    int shot_loop;
};

static volatile LONG g_rate = RATE;
static volatile LONG g_dev_hash, g_prev_hash;
unsigned eb_audio_device_hash(void) { return (unsigned)g_dev_hash; }
unsigned eb_audio_prev_device_hash(void) { return (unsigned)g_prev_hash; }

static unsigned hash_id(const wchar_t *s)
{
    unsigned h = 2166136261u;
    for (; *s; s++)
        h = (h ^ (unsigned)*s) * 16777619u;
    return h ? h : 1u;
}
int eb_audio_rate(void) { return (int)g_rate; }

/* ---------------- producer ---------------- */
static DWORD WINAPI producer_main(LPVOID arg)
{
    eb_audio *a = (eb_audio *)arg;
    static float blk[EB_HOP * 2];
    while (a->run) {
        int need, r;
        eb_engine_params p;
        EnterCriticalSection(&a->cs_fifo);
        need = a->fifo_count < DEPTH;
        LeaveCriticalSection(&a->cs_fifo);
        if (!need) {
            Sleep(20);
            continue;
        }
        EnterCriticalSection(&a->cs_params);
        p = a->params;
        LeaveCriticalSection(&a->cs_params);
        if ((LONG)(a->safe_until - GetTickCount()) > 0)
            p.safe_active = 1;
        EnterCriticalSection(&a->cs_engine);
        r = eb_engine_step(a->engine, &p, blk);
        LeaveCriticalSection(&a->cs_engine);
        if (r < 0) {
            Sleep(100);
            continue;
        }
        if (r == 0) {                        /* silent and paused: nothing queued, wake rarely */
            EnterCriticalSection(&a->cs_fifo);
            a->fifo_count = 0;
            a->cur_pos = 0;
            LeaveCriticalSection(&a->cs_fifo);
            Sleep(80);
            continue;
        }
        EnterCriticalSection(&a->cs_fifo);
        memcpy(a->fifo[(a->fifo_head + a->fifo_count) % DEPTH], blk, sizeof blk);
        a->fifo_count++;
        LeaveCriticalSection(&a->cs_fifo);
    }
    return 0;
}

/* ---------------- render ---------------- */
/* Copies frames from the FIFO into dst, which has nch interleaved channels: the stereo pair goes to the first two, the others stay silent. */
static void fill(eb_audio *a, float *dst, UINT32 frames, int nch)
{
    UINT32 done = 0, i;
    EnterCriticalSection(&a->cs_fifo);
    while (done < frames) {
        UINT32 take;
        const float *src;
        if (a->fifo_count == 0) {
            memset(dst + (size_t)nch * done, 0, sizeof(float) * (size_t)nch * (frames - done));
            break;
        }
        take = EB_HOP - (UINT32)a->cur_pos;
        if (take > frames - done)
            take = frames - done;
        src = a->fifo[a->fifo_head] + 2 * a->cur_pos;
        if (nch == 2) {
            memcpy(dst + 2 * done, src, sizeof(float) * 2 * take);
        } else {
            for (i = 0; i < take; i++) {
                float *d = dst + (size_t)nch * (done + i);
                memset(d, 0, sizeof(float) * (size_t)nch);
                d[0] = src[2 * i];
                if (nch > 1)
                    d[1] = src[2 * i + 1];
            }
        }
        a->cur_pos += (int)take;
        done += take;
        if (a->cur_pos >= EB_HOP) {
            a->cur_pos = 0;
            a->fifo_head = (a->fifo_head + 1) % DEPTH;
            a->fifo_count--;
        }
    }
    for (i = 0; i < frames && a->shot; i++) {          /* the notification sound, over whatever plays (or over silence) */
        float *d = dst + (size_t)nch * i, v = a->shot[a->shot_pos];
        int c;
        for (c = 0; c < nch; c++) {
            float x = d[c] + v;
            d[c] = x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
        }
        if (++a->shot_pos >= a->shot_n) {
            a->shot_pos = 0;
            if (!a->shot_loop) {
                free(a->shot);
                a->shot = NULL;
                a->shot_n = 0;
            }
        }
    }
    LeaveCriticalSection(&a->cs_fifo);
}

static int device_id(IMMDeviceEnumerator *en, wchar_t *out, int cap, IMMDevice **dev_out)
{
    IMMDevice *dev = NULL;
    LPWSTR id = NULL;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev)) || !dev)
        return 1;
    if (FAILED(IMMDevice_GetId(dev, &id)) || !id) {
        IMMDevice_Release(dev);
        return 1;
    }
    lstrcpynW(out, id, cap);
    CoTaskMemFree(id);
    if (dev_out)
        *dev_out = dev;
    else
        IMMDevice_Release(dev);
    return 0;
}

static void read_name(eb_audio *a, IMMDevice *dev)
{
    IPropertyStore *ps = NULL;
    PROPVARIANT pv;
    wchar_t name[128] = L"";
    PropVariantInit(&pv);
    if (SUCCEEDED(IMMDevice_OpenPropertyStore(dev, STGM_READ, &ps)) && ps) {
        if (SUCCEEDED(IPropertyStore_GetValue(ps, &PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal)
            lstrcpynW(name, pv.pwszVal, 128);
        PropVariantClear(&pv);
        IPropertyStore_Release(ps);
    }
    EnterCriticalSection(&a->cs_name);
    lstrcpynW(a->dev_name, name, 128);
    LeaveCriticalSection(&a->cs_name);
}

/* ---------------- device notifications ---------------- */
typedef struct { const IMMNotificationClientVtbl *lpVtbl; eb_audio *a; } nclient;

static HRESULT STDMETHODCALLTYPE nc_qi(IMMNotificationClient *This, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IMMNotificationClient)) {
        *out = This;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE nc_addref(IMMNotificationClient *This) { (void)This; return 2; }
static ULONG STDMETHODCALLTYPE nc_release(IMMNotificationClient *This) { (void)This; return 1; }
static HRESULT STDMETHODCALLTYPE nc_state(IMMNotificationClient *This, LPCWSTR id, DWORD state)
{
    (void)id;
    eb_log("device notification: state of an output changed to 0x%lx", (unsigned long)state);
    SetEvent(((nclient *)This)->a->dev_event);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE nc_added(IMMNotificationClient *This, LPCWSTR id) { (void)id; SetEvent(((nclient *)This)->a->dev_event); return S_OK; }
static HRESULT STDMETHODCALLTYPE nc_removed(IMMNotificationClient *This, LPCWSTR id)
{
    (void)id;
    eb_log("device notification: an output was removed");
    SetEvent(((nclient *)This)->a->dev_event);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE nc_default(IMMNotificationClient *This, EDataFlow flow, ERole role, LPCWSTR id)
{
    (void)id;
    if (flow == eRender && role == eConsole) {
        eb_log("device notification: the default output changed");
        SetEvent(((nclient *)This)->a->dev_event);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE nc_prop(IMMNotificationClient *This, LPCWSTR id, const PROPERTYKEY key) { (void)This; (void)id; (void)key; return S_OK; }

static const IMMNotificationClientVtbl NC_VT = {nc_qi, nc_addref, nc_release, nc_state, nc_added, nc_removed, nc_default, nc_prop};

/* ---------------- one stream on the current default device ---------------- */
/* result: 1 = the device changed or went away, 0 = asked to stop, -1 = could not open or the stream failed */
static int play_on_default(eb_audio *a, IMMDeviceEnumerator *en)
{
    IMMDevice *dev = NULL;
    IAudioClient *client = NULL;
    IAudioRenderClient *render = NULL;
    HANDLE ev = NULL;
    WAVEFORMATEX wf, *mix = NULL;
    UINT32 total = 0;
    wchar_t id0[256], id1[256];
    int result = 0, nch = 2, native = 0;
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    DWORD last_poll;
    HRESULT hr;

    if (device_id(en, id0, 256, &dev)) {
        if (a->fails < 3 || a->fails % 30 == 0)
            eb_log("audio: there is no default output device");
        return -1;
    }
    read_name(a, dev);
    hr = IMMDevice_Activate(dev, &IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&client);
    if (FAILED(hr) || !client) {
        eb_log("audio: Activate failed, HRESULT 0x%08lx", (unsigned long)hr);
        result = -1;
        goto done;
    }
    ZeroMemory(&wf, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wf.nChannels = 2;
    wf.nSamplesPerSec = RATE;
    wf.wBitsPerSample = 32;
    wf.nBlockAlign = (WORD)(wf.nChannels * wf.wBitsPerSample / 8);
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
    hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, &wf, NULL);
    if (FAILED(hr)) {
        eb_log("audio: Initialize with 44100 Hz float stereo failed, HRESULT 0x%08lx; trying the device's own format", (unsigned long)hr);
        IAudioClient_Release(client);
        client = NULL;
        hr = IMMDevice_Activate(dev, &IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&client);
        if (SUCCEEDED(hr) && client && SUCCEEDED(IAudioClient_GetMixFormat(client, &mix)) && mix && mix->nChannels >= 1 && mix->nChannels <= 16 &&
            mix->nSamplesPerSec >= 8000 && mix->nSamplesPerSec <= 192000 && mix->wBitsPerSample == 32) {
            hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 2000000, 0, mix, NULL);
            if (SUCCEEDED(hr)) {
                native = 1;
                nch = mix->nChannels;
                EnterCriticalSection(&a->cs_engine);
                if (eb_engine_set_rate(a->engine, (int)mix->nSamplesPerSec) == 0) {
                    a->engine_rate = (int)mix->nSamplesPerSec;
                    g_rate = a->engine_rate;
                }
                LeaveCriticalSection(&a->cs_engine);
                eb_log("audio: using the device format, %d Hz, %d channels", (int)mix->nSamplesPerSec, nch);
            } else {
                eb_log("audio: Initialize with the device format failed too, HRESULT 0x%08lx", (unsigned long)hr);
            }
        } else {
            eb_log("audio: no usable device format (HRESULT 0x%08lx)", (unsigned long)hr);
            hr = E_FAIL;
        }
        if (FAILED(hr)) {
            result = -1;
            goto done;
        }
    } else if (a->engine_rate != RATE) {            /* back to the normal format after a device that needed its own */
        EnterCriticalSection(&a->cs_engine);
        if (eb_engine_set_rate(a->engine, RATE) == 0) {
            a->engine_rate = RATE;
            g_rate = RATE;
        }
        LeaveCriticalSection(&a->cs_engine);
    }
    ev = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!ev || FAILED(hr = IAudioClient_SetEventHandle(client, ev)) || FAILED(hr = IAudioClient_GetBufferSize(client, &total)) ||
        FAILED(hr = IAudioClient_GetService(client, &IID_IAudioRenderClient, (void **)&render)) || !render) {
        eb_log("audio: setting up the stream failed, HRESULT 0x%08lx", (unsigned long)hr);
        result = -1;
        goto done;
    }
    {   /* prefill with silence so the first event has room */
        BYTE *p = NULL;
        UINT32 bytes_per_frame = (UINT32)nch * 4;
        if (SUCCEEDED(IAudioRenderClient_GetBuffer(render, total, &p)) && p) {
            memset(p, 0, (size_t)total * bytes_per_frame);
            IAudioRenderClient_ReleaseBuffer(render, total, 0);
        }
    }
    hr = IAudioClient_Start(client);
    if (FAILED(hr)) {
        eb_log("audio: Start failed, HRESULT 0x%08lx", (unsigned long)hr);
        result = -1;
        goto done;
    }
    InterlockedExchange(&g_dev_hash, (LONG)hash_id(id0));
    eb_log("audio: playing on a new output%s", native ? " (device format)" : "");
    a->fails = 0;
    if (a->notify)
        a->notify(a->ctx, EB_AUDIO_STARTED);
    last_poll = GetTickCount();
    while (a->run) {
        HANDLE hs[2];
        DWORD w;
        UINT32 pad = 0, avail;
        BYTE *p = NULL;
        hs[0] = ev; hs[1] = a->dev_event;
        w = WaitForMultipleObjects(2, hs, FALSE, 200);
        if (w == WAIT_OBJECT_0) {
            hr = IAudioClient_GetCurrentPadding(client, &pad);
            if (FAILED(hr)) {
                eb_log("audio: GetCurrentPadding failed, HRESULT 0x%08lx (the device went away)", (unsigned long)hr);
                result = 1;
                break;
            }
            avail = total - pad;
            if (avail > 0) {
                hr = IAudioRenderClient_GetBuffer(render, avail, &p);
                if (FAILED(hr) || !p) {
                    eb_log("audio: GetBuffer failed, HRESULT 0x%08lx (the device went away)", (unsigned long)hr);
                    result = 1;
                    break;
                }
                fill(a, (float *)p, avail, nch);
                IAudioRenderClient_ReleaseBuffer(render, avail, 0);
            }
        } else if (w == WAIT_OBJECT_0 + 1) {
            if (device_id(en, id1, 256, NULL) != 0 || lstrcmpW(id0, id1) != 0) {
                result = 1;
                break;
            }
        } else if (w != WAIT_TIMEOUT) {
            result = -1;
            break;
        }
        if (GetTickCount() - last_poll >= 500) {         /* safety net in case a notification never comes */
            last_poll = GetTickCount();
            if (device_id(en, id1, 256, NULL) != 0 || lstrcmpW(id0, id1) != 0) {
                result = 1;
                break;
            }
        }
    }
    IAudioClient_Stop(client);
done:
    if (mix)
        CoTaskMemFree(mix);
    if (render)
        IAudioRenderClient_Release(render);
    if (client)
        IAudioClient_Release(client);
    if (ev)
        CloseHandle(ev);
    if (dev)
        IMMDevice_Release(dev);
    return result;
}

static void on_device_change(eb_audio *a)
{
    InterlockedExchange(&g_prev_hash, g_dev_hash);        /* the device we are leaving, for "resume when it comes back" */
    a->safe_until = GetTickCount() + SAFE_AFTER_CHANGE_MS;
    if (a->pause_on_change) {                            /* nothing may reach the new device */
        EnterCriticalSection(&a->cs_params);
        a->params.playing = 0;
        LeaveCriticalSection(&a->cs_params);
    }
    EnterCriticalSection(&a->cs_fifo);
    a->fifo_count = 0;
    a->cur_pos = 0;
    LeaveCriticalSection(&a->cs_fifo);
    if (a->notify)
        a->notify(a->ctx, EB_AUDIO_DEVICE_CHANGED);
}

static DWORD WINAPI render_main(LPVOID arg)
{
    eb_audio *a = (eb_audio *)arg;
    IMMDeviceEnumerator *en = NULL;
    nclient nc;
    int registered = 0;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    nc.lpVtbl = &NC_VT;
    nc.a = a;
    while (a->run) {
        int r;
        if (!en && FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en))) {
            en = NULL;
            Sleep(1000);
            continue;
        }
        if (!registered && SUCCEEDED(IMMDeviceEnumerator_RegisterEndpointNotificationCallback(en, (IMMNotificationClient *)&nc)))
            registered = 1;
        ResetEvent(a->dev_event);
        r = play_on_default(a, en);
        if (r == 1) {                                    /* the device changed or went away: tell the interface first, then reopen */
            eb_log("audio: the output device changed");
            on_device_change(a);
            Sleep(150);
        } else if (r < 0 && a->run) {
            a->fails++;
            if (a->fails == 3 && a->notify)              /* one message after a few quick retries, not at the first hiccup */
                a->notify(a->ctx, EB_AUDIO_FAILED);
            /* retry quickly at first (a Bluetooth device needs a moment to come up), then once a second */
            WaitForSingleObject(a->dev_event, a->fails < 12 ? 300 : 1000);
        }
    }
    if (en) {
        if (registered)
            IMMDeviceEnumerator_UnregisterEndpointNotificationCallback(en, (IMMNotificationClient *)&nc);
        IMMDeviceEnumerator_Release(en);
    }
    CoUninitialize();
    return 0;
}

/* ---------------- public ---------------- */
eb_audio *eb_audio_create(eb_audio_notify notify, void *ctx)
{
    eb_audio *a = (eb_audio *)calloc(1, sizeof *a);
    if (!a)
        return NULL;
    InitializeCriticalSection(&a->cs_engine);
    InitializeCriticalSection(&a->cs_params);
    InitializeCriticalSection(&a->cs_fifo);
    InitializeCriticalSection(&a->cs_name);
    a->notify = notify;
    a->ctx = ctx;
    a->engine_rate = RATE;
    a->dev_event = CreateEventW(NULL, TRUE, FALSE, NULL);       /* manual reset: every waiter sees it */
    a->engine = eb_engine_new(RATE, (uint64_t)GetTickCount64() * 2654435761u ^ (uint64_t)GetCurrentProcessId());
    if (!a->engine || !a->dev_event) {
        free(a);
        return NULL;
    }
    {
        int i;
        for (i = 0; i < EB_BANDS; i++)
            a->params.target_db[i] = EB_DB_OFF;
        a->params.wind = 1.0;
        a->params.width = 1.0;
        a->params.fade_on = 1;
    }
    a->run = 1;
    a->producer = CreateThread(NULL, 0, producer_main, a, 0, NULL);
    a->renderer = CreateThread(NULL, 0, render_main, a, 0, NULL);
    if (!a->producer || !a->renderer) {
        eb_audio_destroy(a);
        return NULL;
    }
    return a;
}

void eb_audio_destroy(eb_audio *a)
{
    if (!a)
        return;
    free(a->shot);
    a->shot = NULL;
    a->run = 0;
    SetEvent(a->dev_event);
    if (a->renderer) {
        WaitForSingleObject(a->renderer, 3000);
        CloseHandle(a->renderer);
    }
    if (a->producer) {
        WaitForSingleObject(a->producer, 3000);
        CloseHandle(a->producer);
    }
    eb_engine_free(a->engine);
    CloseHandle(a->dev_event);
    DeleteCriticalSection(&a->cs_engine);
    DeleteCriticalSection(&a->cs_params);
    DeleteCriticalSection(&a->cs_fifo);
    DeleteCriticalSection(&a->cs_name);
    free(a);
}

void eb_audio_set_params(eb_audio *a, const eb_engine_params *p)
{
    EnterCriticalSection(&a->cs_params);
    a->params = *p;
    LeaveCriticalSection(&a->cs_params);
}

void eb_audio_play_shot(eb_audio *a, const int16_t *pcm, size_t n, int src_rate, int loop)
{
    size_t out_n, i;
    float *buf;
    int rate = (int)g_rate;
    if (!a || !pcm || n < 2 || src_rate < 8000 || n > 200000)
        return;
    out_n = n * (size_t)rate / (size_t)src_rate;
    buf = (float *)malloc(out_n * sizeof *buf);
    if (!buf)
        return;
    for (i = 0; i < out_n; i++) {                        /* linear resampling to the stream rate */
        double x = (double)i * src_rate / rate;
        size_t k = (size_t)x;
        double f = x - (double)k;
        double s0 = pcm[k < n ? k : n - 1], s1 = pcm[k + 1 < n ? k + 1 : n - 1];
        buf[i] = (float)((s0 + (s1 - s0) * f) / 32768.0);
    }
    EnterCriticalSection(&a->cs_fifo);
    free(a->shot);
    a->shot = buf;
    a->shot_n = out_n;
    a->shot_pos = 0;
    a->shot_loop = loop != 0;
    LeaveCriticalSection(&a->cs_fifo);
}

void eb_audio_stop_shot(eb_audio *a)
{
    if (!a)
        return;
    EnterCriticalSection(&a->cs_fifo);
    free(a->shot);
    a->shot = NULL;
    a->shot_n = 0;
    LeaveCriticalSection(&a->cs_fifo);
}

void eb_audio_set_pause_on_change(eb_audio *a, int on) { InterlockedExchange(&a->pause_on_change, on != 0); }

void eb_audio_request_chime(eb_audio *a)
{
    EnterCriticalSection(&a->cs_engine);
    eb_engine_request_chime(a->engine);
    LeaveCriticalSection(&a->cs_engine);
}

int eb_audio_set_chime_kind(eb_audio *a, int kind)
{
    int r;
    EnterCriticalSection(&a->cs_engine);
    r = eb_engine_set_chime_kind(a->engine, kind);
    LeaveCriticalSection(&a->cs_engine);
    return r;
}

int eb_audio_chiming(eb_audio *a)
{
    int r;
    EnterCriticalSection(&a->cs_engine);
    r = eb_engine_chiming(a->engine);
    LeaveCriticalSection(&a->cs_engine);
    return r;
}

void eb_audio_device_name(eb_audio *a, char *out, int cap)
{
    wchar_t n[128];
    EnterCriticalSection(&a->cs_name);
    lstrcpynW(n, a->dev_name, 128);
    LeaveCriticalSection(&a->cs_name);
    if (!n[0] || WideCharToMultiByte(CP_UTF8, 0, n, -1, out, cap, NULL, NULL) <= 0)
        lstrcpynA(out, "n/a", cap);
}
