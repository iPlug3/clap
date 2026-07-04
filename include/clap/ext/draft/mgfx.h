#pragma once

#include "../../plugin.h"

// clap.mgfx — an experimental GUI extension that lets a plugin render its editor
// with an HTML5-Canvas-style 2D vector API (paths, gradients, text, transforms)
// issued as calls into a host-provided "canvas" wasm import module, while the
// host owns a full retained rendering runtime (in the reference host: iPlug3's
// MGFX runtime — Skia Graphite on Dawn, SDL3 windowing). The plugin never
// touches pixels, shaders or buffers; it only issues drawing verbs during
// render() and reacts to input events.
//
// This is a sibling of the clap.surface draft extension, deliberately kept
// separate rather than folded in as a fourth surface api, because its threading
// model differs: render() runs on the host's own MGFX render thread (a
// CV/vsync-gated thread), not the main thread. The host guarantees the plugin
// is never entered concurrently (see the thread notes below).
//
// It is used together with clap.gui: the plugin implements clap.gui with the
// window api CLAP_WINDOW_API_MGFX, and the host drives painting/input through
// the methods here. clap.gui owns lifecycle and sizing
// (create/get_size/can_resize/set_size/show/hide); this extension owns
// per-frame rendering and input delivery.
//
// Coordinates are logical pixels throughout; the host pre-applies the DPI/scale
// factor before render(), so plugin code is resolution-independent. All drawing
// is done via the "canvas" import module (see the canvas-surface ABI doc), whose
// verbs are no-ops outside render().

static CLAP_CONSTEXPR const char CLAP_EXT_MGFX[] = "clap.mgfx/1";

// clap.gui window api: the plugin draws into the host's MGFX runtime. The
// clap_window pointer passed to clap.gui->set_parent() is the native parent
// (e.g. an NSView via clap_window.cocoa) into which the host embeds its own
// render view. Uses logical pixels; don't call clap_plugin_gui->set_scale().
static const CLAP_CONSTEXPR char CLAP_WINDOW_API_MGFX[] = "mgfx";

#ifdef __cplusplus
extern "C" {
#endif

// --- Event ABI ---------------------------------------------------------------
//
// Input and lifecycle events are delivered one at a time through a single
// event() entry point, as a fixed 48-byte POD (clap_mgfx_event_t). The layout
// contains only u32/i32/f32/char fields at 4-byte alignment and NO pointers, so
// it is byte-for-byte identical on wasm32 and native — the bridge copies the
// struct straight into wasm linear memory with no marshaling.
//
// The extension evolves additively: new event types and new modifier bits may
// be added in later revisions. A plugin MUST ignore event types it does not
// recognise (do not assume the union payload is meaningful for an unknown type).

enum {
   // Pointer moved. common x,y = position (logical px). payload = move.
   CLAP_MGFX_EVENT_POINTER_MOVE = 0,
   // Pointer button pressed/released. common x,y = position. payload = button.
   CLAP_MGFX_EVENT_POINTER_BUTTON = 1,
   // Wheel / trackpad scroll. common x,y = pointer position. payload = wheel.
   CLAP_MGFX_EVENT_WHEEL = 2,
   // Key pressed/released. payload = key. common x,y unused.
   CLAP_MGFX_EVENT_KEY = 3,
   // Text input (a committed UTF-8 chunk). payload = text. common x,y unused.
   CLAP_MGFX_EVENT_TEXT = 4,
   // Pointer entered the surface. common x,y = position. no payload.
   CLAP_MGFX_EVENT_POINTER_ENTER = 5,
   // Pointer left the surface. no payload.
   CLAP_MGFX_EVENT_POINTER_LEAVE = 6,
   // Keyboard focus gained/lost. payload = focus.
   CLAP_MGFX_EVENT_FOCUS = 7,
   // The surface was resized. payload = resize (new logical size).
   CLAP_MGFX_EVENT_RESIZE = 8,
   // The DPI / scale factor changed. payload = scale.
   CLAP_MGFX_EVENT_SCALE_CHANGED = 9,
};

// Modifier bitmask (clap_mgfx_event_t.modifiers). Left/right variants are
// collapsed into one bit each.
enum {
   CLAP_MGFX_MOD_SHIFT = 1 << 0,
   CLAP_MGFX_MOD_CTRL  = 1 << 1,
   CLAP_MGFX_MOD_ALT   = 1 << 2,
   CLAP_MGFX_MOD_GUI   = 1 << 3, // Command (macOS) / Windows key / Super
   CLAP_MGFX_MOD_CAPS  = 1 << 4, // caps lock active
   CLAP_MGFX_MOD_NUM   = 1 << 5, // num lock active
};

// Pointer button ids (clap_mgfx_pointer_button.button), HTML MouseEvent.button
// convention (== SDL button number minus 1).
enum {
   CLAP_MGFX_BUTTON_LEFT   = 0,
   CLAP_MGFX_BUTTON_MIDDLE = 1,
   CLAP_MGFX_BUTTON_RIGHT  = 2,
};

typedef struct clap_mgfx_pointer_move {
   float    xrel;    // movement since previous move, logical px
   float    yrel;
   uint32_t buttons; // bitmask of currently-held buttons: 1<<CLAP_MGFX_BUTTON_*
   uint32_t _pad;
} clap_mgfx_pointer_move_t;

typedef struct clap_mgfx_pointer_button {
   uint32_t button; // CLAP_MGFX_BUTTON_*
   uint32_t down;   // 1 = pressed, 0 = released
   uint32_t clicks; // 1 = single, 2 = double, ... (host click-count)
   uint32_t _pad;
} clap_mgfx_pointer_button_t;

typedef struct clap_mgfx_wheel {
   float    dx;      // horizontal scroll, logical units
   float    dy;      // vertical scroll, logical units
   uint32_t flipped; // 1 if the OS "natural"/inverted direction is applied
   uint32_t _pad;
} clap_mgfx_wheel_t;

typedef struct clap_mgfx_key {
   uint32_t scancode; // SDL3 physical scancode (layout-independent)
   uint32_t keycode;  // SDL3 virtual keycode (layout-dependent)
   uint32_t down;     // 1 = pressed, 0 = released
   uint32_t repeat;   // 1 if this is an auto-repeat
} clap_mgfx_key_t;

typedef struct clap_mgfx_text {
   // A committed UTF-8 chunk, NUL-terminated if it fits. Longer commits (e.g.
   // an IME batch) are split across multiple TEXT events by the host.
   char utf8[32];
} clap_mgfx_text_t;

typedef struct clap_mgfx_focus {
   uint32_t focused; // 1 = gained keyboard focus, 0 = lost
   uint32_t _pad[3];
} clap_mgfx_focus_t;

typedef struct clap_mgfx_resize {
   uint32_t width;  // new logical size, px
   uint32_t height;
   uint32_t _pad[2];
} clap_mgfx_resize_t;

typedef struct clap_mgfx_scale {
   float    scale;   // new DPI scale factor (e.g. 2.0 for a Retina display)
   uint32_t _pad[3];
} clap_mgfx_scale_t;

typedef struct clap_mgfx_event {
   uint32_t type;      // one of CLAP_MGFX_EVENT_*
   uint32_t modifiers; // CLAP_MGFX_MOD_* bitmask (state at event time)
   float    x;         // pointer position, logical px (per-type; see above)
   float    y;
   union {
      clap_mgfx_pointer_move_t   move;
      clap_mgfx_pointer_button_t button;
      clap_mgfx_wheel_t          wheel;
      clap_mgfx_key_t            key;
      clap_mgfx_text_t           text;
      clap_mgfx_focus_t          focus;
      clap_mgfx_resize_t         resize;
      clap_mgfx_scale_t          scale;
      char                       raw[32];
   } payload;
} clap_mgfx_event_t;

#ifdef CLAP_HAS_CXX11
static_assert(sizeof(clap_mgfx_event_t) == 48, "clap_mgfx_event_t must be 48 bytes (stable wasm32/native ABI)");
#endif

typedef struct clap_plugin_mgfx {
   // Draws one frame.
   //   time_ms:  monotonic time since gui create, milliseconds
   //   delta_ms: time since the previous render(), milliseconds
   // The host has bound the frame's drawing target before this call; the plugin
   // issues "canvas" import verbs to paint. All coordinates are logical pixels.
   //
   // THREAD: called on the host's MGFX render thread (NOT the main thread). This
   // deviates from clap.surface deliberately. render() and event() are never
   // entered concurrently with each other. For a single-instance plugin the
   // host also guarantees they never run concurrently with audio processing.
   // A plugin that opts into concurrent audio (imports shared memory and
   // exports __stack_pointer + the TLS helpers, giving it a dedicated audio
   // instance) loses that guarantee: render()/event() MAY run concurrently
   // with process(), and any state shared between UI and DSP code must use
   // atomics.
   void(CLAP_ABI *render)(const clap_plugin_t *plugin, double time_ms, double delta_ms);

   // Delivers one input/lifecycle event. `ev` is owned by the host and valid
   // only for the duration of the call. Unknown ev->type values must be ignored.
   // [main-thread]
   void(CLAP_ABI *event)(const clap_plugin_t *plugin, const clap_mgfx_event_t *ev);
} clap_plugin_mgfx_t;

typedef struct clap_host_mgfx {
   // Ask the host to schedule another render() (e.g. for an animation). The host
   // may coalesce requests and paints at its own cadence (typically display
   // refresh). Without this, the host still repaints on resize/damage.
   // [thread-safe]
   void(CLAP_ABI *request_frame)(const clap_host_t *host);
} clap_host_mgfx_t;

#ifdef __cplusplus
}
#endif
