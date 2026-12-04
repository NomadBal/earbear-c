/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <string.h>
#include "audio.h"

#define RATE 44100
#define DEPTH 6                 /* blocks kept ready: 6 x 46 ms */
#define SAFE_AFTER_CHANGE_MS 4000

struct eb_audio {
    eb_engine *engine;
    CRITICAL_SECTION cs_engine, cs_params, cs_fifo, cs_name;
    eb_engine_params params;
    float fifo[DEPTH][EB_HOP * 2];
    int fifo_head, fifo_count, cur_pos;      /* cur_pos: frame position inside the block at the head */
    volatile LONG run;
    HANDLE producer, renderer;
    eb_audio_notify notify;
    void *ctx;
    DWORD safe_until;                        /* GetTickCount value until which rises are slow */
    wchar_t dev_name[128];
    int failed_reported;
};

int eb_audio_rate(void) { return RATE; }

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
static void fill(eb_audio *a, float *dst, UINT32 frames)
{
    UINT32 done = 0;
    EnterCriticalSection(&a->cs_fifo);
    while (done < frames) {
        UINT32 take;
        if (a->fifo_count == 0) {
            memset(dst + 2 * done, 0, sizeof(float) * 2 * (frames - done));
            break;
        }
        take = EB_HOP - (UINT32)a->cur_pos;
        if (take > frames - done)
            take = frames - done;
        memcpy(dst + 2 * done, a->fifo[a->fifo_head] + 2 * a->cur_pos, sizeof(float) * 2 * take);
        a->cur_pos += (int)take;
        done += take;
        if (a->cur_pos >= EB_HOP) {
            a->cur_pos = 0;
            a->fifo_head = (a->fifo_head + 1) % DEPTH;
            a->fifo_count--;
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

/* Plays on the current default device until it changes, the engine stops or an error happens. 1 = device changed. */
static int play_on_default(eb_audio *a, IMMDeviceEnumerator *en)
{
    IMMDevice *dev = NULL;
    IAudioClient *client = NULL;
    IAudioRenderClient *render = NULL;
    HANDLE ev = NULL;
    WAVEFORMATEX wf;
    UINT32 total = 0;
    wchar_t id0[256], id1[256];
    int result = 0;
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    DWORD last_poll;

    if (device_id(en, id0, 256, &dev))
        return -1;
    read_name(a, dev);
    if (FAILED(IMMDevice_Activate(dev, &IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&client)) || !client) {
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
    if (FAILED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, &wf, NULL))) {
        result = -1;
        goto done;
    }
    ev = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!ev || FAILED(IAudioClient_SetEventHandle(client, ev)) || FAILED(IAudioClient_GetBufferSize(client, &total)) ||
        FAILED(IAudioClient_GetService(client, &IID_IAudioRenderClient, (void **)&render)) || !render) {
        result = -1;
        goto done;
    }
    {   /* prefill with silence so the first event has room */
        BYTE *p = NULL;
        if (SUCCEEDED(IAudioRenderClient_GetBuffer(render, total, &p)) && p) {
            memset(p, 0, (size_t)total * wf.nBlockAlign);
            IAudioRenderClient_ReleaseBuffer(render, total, 0);
        }
    }
    if (FAILED(IAudioClient_Start(client))) {
        result = -1;
        goto done;
    }
    if (a->notify)
        a->notify(a->ctx, EB_AUDIO_STARTED);
    last_poll = GetTickCount();
    while (a->run) {
        DWORD w = WaitForSingleObject(ev, 200);
        UINT32 pad = 0, avail;
        BYTE *p = NULL;
        if (w == WAIT_OBJECT_0) {
            if (FAILED(IAudioClient_GetCurrentPadding(client, &pad))) {
                result = -1;
                break;
            }
            avail = total - pad;
            if (avail > 0) {
                if (FAILED(IAudioRenderClient_GetBuffer(render, avail, &p)) || !p) {
                    result = -1;
                    break;
                }
                fill(a, (float *)p, avail);
                IAudioRenderClient_ReleaseBuffer(render, avail, 0);
            }
        } else if (w != WAIT_TIMEOUT) {
            result = -1;
            break;
        }
        if (GetTickCount() - last_poll >= 500) {         /* has the default output device changed? */
            last_poll = GetTickCount();
            if (device_id(en, id1, 256, NULL) == 0 && lstrcmpW(id0, id1) != 0) {
                result = 1;
                break;
            }
        }
    }
    IAudioClient_Stop(client);
done:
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

static DWORD WINAPI render_main(LPVOID arg)
{
    eb_audio *a = (eb_audio *)arg;
    IMMDeviceEnumerator *en = NULL;
    int first = 1;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    while (a->run) {
        int r;
        if (!en && FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en))) {
            en = NULL;
            Sleep(1000);
            continue;
        }
        r = play_on_default(a, en);
        if (r == 1) {                                    /* new device: noise rises slowly, interface is told */
            a->safe_until = GetTickCount() + SAFE_AFTER_CHANGE_MS;
            EnterCriticalSection(&a->cs_fifo);
            a->fifo_count = 0;
            a->cur_pos = 0;
            LeaveCriticalSection(&a->cs_fifo);
            if (a->notify)
                a->notify(a->ctx, EB_AUDIO_DEVICE_CHANGED);
            a->failed_reported = 0;
        } else if (r < 0 && a->run) {
            if (!a->failed_reported && a->notify) {
                a->failed_reported = 1;
                a->notify(a->ctx, EB_AUDIO_FAILED);
            }
            Sleep(1000);                                 /* no device or a failure: try again in a second */
        }
        (void)first;
    }
    if (en)
        IMMDeviceEnumerator_Release(en);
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
    a->engine = eb_engine_new(RATE, (uint64_t)GetTickCount64() * 2654435761u ^ (uint64_t)GetCurrentProcessId());
    if (!a->engine) {
        free(a);
        return NULL;
    }
    {
        int i;
        for (i = 0; i < EB_BANDS; i++)
            a->params.target_db[i] = EB_DB_OFF;
        a->params.wind = 1.0;
        a->params.trim = 1.0;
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
    a->run = 0;
    if (a->renderer) {
        WaitForSingleObject(a->renderer, 3000);
        CloseHandle(a->renderer);
    }
    if (a->producer) {
        WaitForSingleObject(a->producer, 3000);
        CloseHandle(a->producer);
    }
    eb_engine_free(a->engine);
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

double eb_audio_trim_for(eb_audio *a, const double db[EB_BANDS])
{
    double t;
    EnterCriticalSection(&a->cs_engine);
    t = eb_engine_trim_for(a->engine, db);
    LeaveCriticalSection(&a->cs_engine);
    return t;
}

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
