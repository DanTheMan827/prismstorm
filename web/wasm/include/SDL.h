// Prism Storm
// Copyright (C) 2026 Daniel Radtke
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

// Browser SDL2 subset implemented by web/wasm/sdl_shim.cpp + platform.js (same API/ABI as SDL2 2.x).
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint8_t Uint8; typedef int8_t Sint8; typedef uint16_t Uint16; typedef int16_t Sint16;
typedef uint32_t Uint32; typedef int32_t Sint32; typedef uint64_t Uint64; typedef int64_t Sint64;
typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;
#define SDLCALL
#define SDL_VERSION_ATLEAST(X, Y, Z) 1  /* implements the 2.0.18+ API subset */
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct _SDL_GameController SDL_GameController;
typedef struct _SDL_Joystick SDL_Joystick;
typedef Sint32 SDL_JoystickID;
typedef struct { float x, y; } SDL_FPoint;
typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { SDL_FPoint position; SDL_Color color; SDL_FPoint tex_coord; } SDL_Vertex;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef enum { SDL_BLENDMODE_NONE = 0, SDL_BLENDMODE_BLEND = 1, SDL_BLENDMODE_ADD = 2, SDL_BLENDMODE_MOD = 4 } SDL_BlendMode;
#define SDL_INIT_TIMER 0x1u
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_GAMECONTROLLER 0x2000u
#define SDL_WINDOW_FULLSCREEN 0x1u
#define SDL_WINDOW_RESIZABLE 0x20u
#define SDL_WINDOW_ALLOW_HIGHDPI 0x2000u
#define SDL_WINDOW_FULLSCREEN_DESKTOP (0x1u | 0x1000u)
#define SDL_WINDOWPOS_CENTERED 0x2FFF0000u
#define SDL_RENDERER_SOFTWARE 1u
#define SDL_RENDERER_ACCELERATED 2u
#define SDL_RENDERER_PRESENTVSYNC 4u
#define SDL_DISABLE 0
#define SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"
enum { SDL_QUIT = 0x100, SDL_WINDOWEVENT = 0x200, SDL_KEYDOWN = 0x300, SDL_KEYUP, SDL_MOUSEMOTION = 0x400,
       SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_CONTROLLERAXISMOTION = 0x650, SDL_CONTROLLERBUTTONDOWN,
       SDL_CONTROLLERBUTTONUP, SDL_CONTROLLERDEVICEADDED, SDL_CONTROLLERDEVICEREMOVED };
enum { SDL_WINDOWEVENT_FOCUS_LOST = 13 };
typedef enum {
    SDL_SCANCODE_A = 4, SDL_SCANCODE_D = 7, SDL_SCANCODE_F = 9, SDL_SCANCODE_M = 16, SDL_SCANCODE_N = 17,
    SDL_SCANCODE_P = 19, SDL_SCANCODE_S = 22, SDL_SCANCODE_W = 26, SDL_SCANCODE_RETURN = 40,
    SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_F11 = 68, SDL_SCANCODE_RIGHT = 79,
    SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82, SDL_SCANCODE_KP_ENTER = 88,
    SDL_NUM_SCANCODES = 512
} SDL_Scancode;
#define KMOD_ALT 0x0300
typedef Sint32 SDL_Keycode;
typedef struct { SDL_Scancode scancode; SDL_Keycode sym; Uint16 mod; Uint32 unused; } SDL_Keysym;
typedef struct { Uint32 type, timestamp, windowID; Uint8 state, repeat, padding2, padding3; SDL_Keysym keysym; } SDL_KeyboardEvent;
typedef struct { Uint32 type, timestamp, windowID; Uint8 event, padding1, padding2, padding3; Sint32 data1, data2; } SDL_WindowEvent;
typedef struct { Uint32 type, timestamp, windowID, which, state; Sint32 x, y, xrel, yrel; } SDL_MouseMotionEvent;
typedef struct { Uint32 type, timestamp, windowID, which; Uint8 button, state, clicks, padding1; Sint32 x, y; } SDL_MouseButtonEvent;
typedef struct { Uint32 type, timestamp; Sint32 which; } SDL_ControllerDeviceEvent;
typedef struct { Uint32 type, timestamp; SDL_JoystickID which; Uint8 button, state, padding1, padding2; } SDL_ControllerButtonEvent;
typedef union {
    Uint32 type; SDL_WindowEvent window; SDL_KeyboardEvent key; SDL_MouseMotionEvent motion;
    SDL_MouseButtonEvent button; SDL_ControllerDeviceEvent cdevice; SDL_ControllerButtonEvent cbutton; Uint8 padding[56];
} SDL_Event;
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_RIGHT 3
typedef enum { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX,
               SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT } SDL_GameControllerAxis;
typedef enum { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
               SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_START,
               SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
               SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
               SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT } SDL_GameControllerButton;
typedef Uint16 SDL_AudioFormat;
typedef Uint32 SDL_AudioDeviceID;
typedef void (*SDL_AudioCallback)(void*, Uint8*, int);
typedef struct { int freq; SDL_AudioFormat format; Uint8 channels, silence; Uint16 samples, padding; Uint32 size;
                 SDL_AudioCallback callback; void* userdata; } SDL_AudioSpec;
#define AUDIO_F32SYS 0x8120
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 0x1
#define SDL_PIXELFORMAT_RGB24 0x17101803u

int SDL_Init(Uint32); void SDL_Quit(void); const char* SDL_GetError(void); void SDL_Log(const char*, ...);
SDL_bool SDL_SetHint(const char*, const char*);
SDL_Window* SDL_CreateWindow(const char*, int, int, int, int, Uint32); void SDL_DestroyWindow(SDL_Window*);
int SDL_SetWindowFullscreen(SDL_Window*, Uint32); Uint32 SDL_GetWindowFlags(SDL_Window*);
void SDL_GetWindowSize(SDL_Window*, int*, int*); void SDL_SetWindowSize(SDL_Window*, int, int);
SDL_Renderer* SDL_CreateRenderer(SDL_Window*, int, Uint32); void SDL_DestroyRenderer(SDL_Renderer*);
int SDL_GetRendererOutputSize(SDL_Renderer*, int*, int*); int SDL_SetRenderDrawBlendMode(SDL_Renderer*, SDL_BlendMode);
int SDL_SetRenderDrawColor(SDL_Renderer*, Uint8, Uint8, Uint8, Uint8); int SDL_RenderClear(SDL_Renderer*);
void SDL_RenderPresent(SDL_Renderer*);
int SDL_RenderGeometry(SDL_Renderer*, SDL_Texture*, const SDL_Vertex*, int, const int*, int);
int SDL_RenderReadPixels(SDL_Renderer*, const SDL_Rect*, Uint32, void*, int);
int SDL_PollEvent(SDL_Event*); Uint64 SDL_GetPerformanceCounter(void); Uint64 SDL_GetPerformanceFrequency(void);
const Uint8* SDL_GetKeyboardState(int*); int SDL_ShowCursor(int); char* SDL_GetPrefPath(const char*, const char*);
void SDL_free(void*);
int SDL_NumJoysticks(void); SDL_bool SDL_IsGameController(int); SDL_GameController* SDL_GameControllerOpen(int);
void SDL_GameControllerClose(SDL_GameController*); Sint16 SDL_GameControllerGetAxis(SDL_GameController*, SDL_GameControllerAxis);
Uint8 SDL_GameControllerGetButton(SDL_GameController*, SDL_GameControllerButton);
SDL_Joystick* SDL_GameControllerGetJoystick(SDL_GameController*); SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick*);
int SDL_GameControllerRumble(SDL_GameController*, Uint16, Uint16, Uint32);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char*, int, const SDL_AudioSpec*, SDL_AudioSpec*, int);
void SDL_PauseAudioDevice(SDL_AudioDeviceID, int); void SDL_CloseAudioDevice(SDL_AudioDeviceID);
void SDL_LockAudioDevice(SDL_AudioDeviceID); void SDL_UnlockAudioDevice(SDL_AudioDeviceID);
#ifdef __cplusplus
}
#endif
