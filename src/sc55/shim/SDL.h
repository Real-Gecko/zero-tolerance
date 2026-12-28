// The Nuked-SC55 sources are written for SDL2 and run their own window, audio
// device and threads. Here only their emulation core is used (core.cpp), so
// these stand in for SDL2 with calls that do nothing.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define SDLCALL
#define SDL_INIT_AUDIO 0
#define SDL_INIT_VIDEO 0
#define SDL_INIT_TIMER 0
#define AUDIO_S16SYS 1
#define AUDIO_S16LSB 1
#define AUDIO_S16MSB 2
#define AUDIO_S8 3
#define AUDIO_U8 4
#define AUDIO_U16LSB 5
#define AUDIO_U16MSB 6
#define AUDIO_S32LSB 7
#define AUDIO_S32MSB 8
#define AUDIO_F32LSB 9
#define AUDIO_F32MSB 10

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t SDL_AudioDeviceID;
struct SDL_atomic_t {
    int value;
};
struct SDL_AudioSpec {
    int freq;
    uint16_t format;
    uint8_t channels, silence;
    uint16_t samples, padding;
    uint32_t size;
    void (*callback)(void*, Uint8*, int);
    void* userdata;
};
struct SDL_mutex;
struct SDL_Thread;

#define SDL_AtomicGet(a) ((a)->value)
#define SDL_Init(flags) 0
#define SDL_Quit() ((void)0)
#define SDL_GetError() ""
#define SDL_Delay(ms) ((void)0)
#define SDL_CreateMutex() ((SDL_mutex*)0)
#define SDL_DestroyMutex(m) ((void)(m))
#define SDL_LockMutex(m) ((void)(m))
#define SDL_UnlockMutex(m) ((void)(m))
#define SDL_CreateThread(fn, name, data) ((void)(fn), (SDL_Thread*)0)
#define SDL_WaitThread(t, status) ((void)(t))
#define SDL_GetNumAudioDevices(capture) 0
#define SDL_GetAudioDeviceName(i, capture) ""
#define SDL_OpenAudioDevice(name, capture, want, got, changes) ((void)(name), (void)(want), (void)(got), 0u)
#define SDL_PauseAudioDevice(d, pause) ((void)(d))
#define SDL_CloseAudio() ((void)0)
