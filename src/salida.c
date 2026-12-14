/*
 * Ritmotron by DarthPoti - los avisos por una salida de audio elegida
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Pedido tras la beta 2: poder elegir por que salida suenan los avisos (unos
 * cascos USB, una salida que no use el juego ni el sistema...) en vez de la
 * monitorizacion de OBS, que es una sola para todo. Cada sistema con lo suyo,
 * sin bibliotecas nuevas:
 *  - Windows: WASAPI en modo compartido (formato de mezcla del dispositivo).
 *  - macOS: AudioQueue con el UID del dispositivo.
 *  - Linux: PulseAudio/PipeWire (libpulse-simple, cargada solo al usarla).
 * Los sonidos son cortos (menos de 1 s): se abre, suena y se cierra.
 */
#include "salida.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void pon_err(char *err, size_t n, const char *txt)
{
	if (err && n)
		snprintf(err, n, "%s", txt);
}

static bool es_defecto(const char *id)
{
	return !id || !*id || strcmp(id, "default") == 0;
}

/* remuestreo lineal (el tono es suave: basta) */
static float muestra(const float *m, size_t n, double pos)
{
	size_t i = (size_t)pos;
	if (i + 1 >= n)
		return i < n ? m[i] : 0.0f;
	double f = pos - (double)i;
	return (float)(m[i] * (1.0 - f) + m[i + 1] * f);
}

#ifdef _WIN32
/* ------------------------------------------------------------ Windows */
#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

/* GUID propios: asi no dependemos de libuuid ni de que OBS los exporte */
static const GUID RT_CLSID_MMDeviceEnumerator = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID RT_IID_IMMDeviceEnumerator = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID RT_IID_IAudioClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID RT_IID_IAudioRenderClient = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
static const GUID RT_SUBTYPE_FLOAT = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

bool rt_salida_tocar(const char *id, const float *m, size_t n, uint32_t rate, float vol, char *err, size_t err_size)
{
	HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	bool com = SUCCEEDED(hr);
	IMMDeviceEnumerator *en = NULL;
	IMMDevice *dev = NULL;
	IAudioClient *cl = NULL;
	IAudioRenderClient *rc = NULL;
	WAVEFORMATEX *wf = NULL;
	bool ok = false;

	hr = CoCreateInstance(&RT_CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &RT_IID_IMMDeviceEnumerator, (void **)&en);
	if (FAILED(hr)) {
		pon_err(err, err_size, "WASAPI no disponible");
		goto fin;
	}
	if (es_defecto(id)) {
		hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev);
	} else {
		int wn = MultiByteToWideChar(CP_UTF8, 0, id, -1, NULL, 0);
		wchar_t *w = calloc((size_t)(wn > 0 ? wn : 1), sizeof(wchar_t));
		if (!w)
			goto fin;
		MultiByteToWideChar(CP_UTF8, 0, id, -1, w, wn);
		hr = IMMDeviceEnumerator_GetDevice(en, w, &dev);
		free(w);
	}
	if (FAILED(hr) || !dev) {
		pon_err(err, err_size, "no se encuentra la salida elegida (¿desconectada?)");
		goto fin;
	}
	hr = IMMDevice_Activate(dev, &RT_IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&cl);
	if (FAILED(hr) || IAudioClient_GetMixFormat(cl, &wf) != S_OK || !wf) {
		pon_err(err, err_size, "la salida elegida no se puede abrir");
		goto fin;
	}
	bool flotante = wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
	if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22)
		flotante = IsEqualGUID(&((WAVEFORMATEXTENSIBLE *)wf)->SubFormat, &RT_SUBTYPE_FLOAT);
	int bits = wf->wBitsPerSample, ch = wf->nChannels;
	if ((!(flotante && bits == 32) && !(!flotante && (bits == 16 || bits == 32))) || ch < 1) {
		pon_err(err, err_size, "formato de la salida no admitido");
		goto fin;
	}
	hr = IAudioClient_Initialize(cl, AUDCLNT_SHAREMODE_SHARED, 0, 2000000 /* 200 ms */, 0, wf, NULL);
	UINT32 cap = 0;
	if (FAILED(hr) || FAILED(IAudioClient_GetBufferSize(cl, &cap)) ||
	    FAILED(IAudioClient_GetService(cl, &RT_IID_IAudioRenderClient, (void **)&rc))) {
		pon_err(err, err_size, "la salida elegida está ocupada o no admite el sonido");
		goto fin;
	}
	double paso = (double)rate / (double)wf->nSamplesPerSec;
	size_t total = (size_t)((double)n / paso) + 1;
	size_t hecho = 0;
	bool empezado = false;
	DWORD t0 = GetTickCount();
	while (hecho < total) {
		UINT32 pad = 0;
		if (FAILED(IAudioClient_GetCurrentPadding(cl, &pad)))
			break;
		UINT32 libre = cap - pad;
		if (libre > total - hecho)
			libre = (UINT32)(total - hecho);
		BYTE *buf = NULL;
		if (libre && SUCCEEDED(IAudioRenderClient_GetBuffer(rc, libre, &buf)) && buf) {
			for (UINT32 i = 0; i < libre; i++) {
				float v = muestra(m, n, (double)(hecho + i) * paso) * vol;
				if (v > 1.0f)
					v = 1.0f;
				if (v < -1.0f)
					v = -1.0f;
				for (int c = 0; c < ch; c++) {
					size_t k = (size_t)i * ch + c;
					if (flotante)
						((float *)buf)[k] = v;
					else if (bits == 16)
						((int16_t *)buf)[k] = (int16_t)(v * 32767.0f);
					else
						((int32_t *)buf)[k] = (int32_t)(v * 2147483647.0f);
				}
			}
			IAudioRenderClient_ReleaseBuffer(rc, libre, 0);
			hecho += libre;
		}
		if (!empezado) {
			IAudioClient_Start(cl);
			empezado = true;
		}
		if (GetTickCount() - t0 > 5000)
			break; /* nunca se queda colgado */
		Sleep(10);
	}
	/* que acabe de sonar lo que queda en el bufer */
	for (int i = 0; i < 50; i++) {
		UINT32 pad = 0;
		if (FAILED(IAudioClient_GetCurrentPadding(cl, &pad)) || pad == 0)
			break;
		Sleep(10);
	}
	if (empezado)
		IAudioClient_Stop(cl);
	ok = hecho >= total;
	if (!ok)
		pon_err(err, err_size, "la salida dejó de responder");
fin:
	if (rc)
		IAudioRenderClient_Release(rc);
	if (wf)
		CoTaskMemFree(wf);
	if (cl)
		IAudioClient_Release(cl);
	if (dev)
		IMMDevice_Release(dev);
	if (en)
		IMMDeviceEnumerator_Release(en);
	if (com)
		CoUninitialize();
	return ok;
}

#elif defined(__APPLE__)
/* ------------------------------------------------------------ macOS */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <unistd.h>

static void aq_cb(void *d, AudioQueueRef q, AudioQueueBufferRef b)
{
	(void)d;
	(void)q;
	(void)b;
}

bool rt_salida_tocar(const char *id, const float *m, size_t n, uint32_t rate, float vol, char *err, size_t err_size)
{
	AudioStreamBasicDescription f = {0};
	f.mSampleRate = rate;
	f.mFormatID = kAudioFormatLinearPCM;
	f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
	f.mBytesPerPacket = 4;
	f.mFramesPerPacket = 1;
	f.mBytesPerFrame = 4;
	f.mChannelsPerFrame = 1;
	f.mBitsPerChannel = 32;
	AudioQueueRef q = NULL;
	/* sin run loop: AudioQueue usa su propio hilo */
	if (AudioQueueNewOutput(&f, aq_cb, NULL, NULL, NULL, 0, &q) != noErr || !q) {
		pon_err(err, err_size, "CoreAudio no disponible");
		return false;
	}
	if (!es_defecto(id)) {
		CFStringRef uid = CFStringCreateWithCString(NULL, id, kCFStringEncodingUTF8);
		OSStatus st = uid ? AudioQueueSetProperty(q, kAudioQueueProperty_CurrentDevice, &uid, sizeof(uid)) : -1;
		if (uid)
			CFRelease(uid);
		if (st != noErr) {
			AudioQueueDispose(q, true);
			pon_err(err, err_size, "no se encuentra la salida elegida (¿desconectada?)");
			return false;
		}
	}
	UInt32 bytes = (UInt32)(n * sizeof(float));
	AudioQueueBufferRef b = NULL;
	if (AudioQueueAllocateBuffer(q, bytes, &b) != noErr || !b) {
		AudioQueueDispose(q, true);
		pon_err(err, err_size, "sin memoria para el sonido");
		return false;
	}
	float *dst = (float *)b->mAudioData;
	for (size_t i = 0; i < n; i++)
		dst[i] = m[i] * vol;
	b->mAudioDataByteSize = bytes;
	bool ok = AudioQueueEnqueueBuffer(q, b, 0, NULL) == noErr && AudioQueueStart(q, NULL) == noErr;
	if (ok)
		usleep((useconds_t)((double)n / rate * 1e6) + 150000);
	else
		pon_err(err, err_size, "la salida elegida no se puede abrir");
	AudioQueueStop(q, true);
	AudioQueueDispose(q, true);
	(void)muestra;
	return ok;
}

#else
/* ------------------------------------------------------------ Linux */
#include <dlfcn.h>
#include <pthread.h>

typedef struct {
	int format;
	uint32_t rate;
	uint8_t channels;
} rt_pa_spec;
#define RT_PA_FLOAT32LE 5
#define RT_PA_PLAYBACK 1

static struct {
	bool intentado, ok;
	void *(*nuevo)(const char *, const char *, int, const char *, const char *, const rt_pa_spec *, const void *,
		       const void *, int *);
	int (*escribe)(void *, const void *, size_t, int *);
	int (*vacia)(void *, int *);
	void (*libera)(void *);
} PA;
static pthread_mutex_t pa_mtx = PTHREAD_MUTEX_INITIALIZER;

static bool carga_pulse(void)
{
	pthread_mutex_lock(&pa_mtx);
	if (!PA.intentado) {
		PA.intentado = true;
		void *h = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
		if (h) {
			*(void **)&PA.nuevo = dlsym(h, "pa_simple_new");
			*(void **)&PA.escribe = dlsym(h, "pa_simple_write");
			*(void **)&PA.vacia = dlsym(h, "pa_simple_drain");
			*(void **)&PA.libera = dlsym(h, "pa_simple_free");
			PA.ok = PA.nuevo && PA.escribe && PA.vacia && PA.libera;
		}
	}
	bool ok = PA.ok;
	pthread_mutex_unlock(&pa_mtx);
	return ok;
}

bool rt_salida_tocar(const char *id, const float *m, size_t n, uint32_t rate, float vol, char *err, size_t err_size)
{
	if (!carga_pulse()) {
		pon_err(err, err_size, "falta libpulse-simple (PulseAudio/PipeWire)");
		return false;
	}
	rt_pa_spec ss = {RT_PA_FLOAT32LE, rate, 1};
	int e = 0;
	void *s = PA.nuevo(NULL, "Ritmotron", RT_PA_PLAYBACK, es_defecto(id) ? NULL : id, "Ritmotron · Avisos", &ss, NULL,
			   NULL, &e);
	if (!s) {
		pon_err(err, err_size, "no se encuentra la salida elegida (¿desconectada?)");
		return false;
	}
	float *buf = malloc(n * sizeof(float));
	bool ok = buf != NULL;
	if (buf) {
		for (size_t i = 0; i < n; i++)
			buf[i] = m[i] * vol;
		ok = PA.escribe(s, buf, n * sizeof(float), &e) == 0 && PA.vacia(s, &e) == 0;
		free(buf);
	}
	PA.libera(s);
	if (!ok)
		pon_err(err, err_size, "la salida dejó de responder");
	(void)muestra;
	return ok;
}
#endif
