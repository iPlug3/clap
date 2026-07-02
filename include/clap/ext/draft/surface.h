#pragma once

#include "../../plugin.h"

// This extension lets a plugin render its GUI into a host-provided drawing
// surface — a 2D CPU framebuffer, a GLES 3.0 / WebGL2 context, or a WebGPU
// device — instead of a native window or a webview. It is the "framebuffer" analogue of
// the webview draft extension: the host owns the surface and the event loop,
// the plugin only draws and reacts to input. This keeps plugin GUIs sandboxed
// and portable (identical code native and in-browser), which suits WebAssembly
// plugins in particular.
//
// It is used together with clap.gui: the plugin implements clap.gui with the
// window api CLAP_WINDOW_API_SURFACE, and the host drives painting/input
// through the methods below. clap.gui owns lifecycle and sizing
// (create/get_size/can_resize/set_size/set_scale/show/hide); this extension
// owns per-frame rendering and input delivery.

static CLAP_CONSTEXPR const char CLAP_EXT_SURFACE[] = "clap.surface/1";

// clap.gui window api: the plugin draws into a host-provided surface.
// The clap_window pointer passed to clap.gui->set_parent() is NULL; the host
// provides the drawing surface out-of-band and calls render() below.
// Uses logical pixels; don't call clap_plugin_gui->set_scale().
static const CLAP_CONSTEXPR char CLAP_WINDOW_API_SURFACE[] = "surface";

#ifdef __cplusplus
extern "C" {
#endif

// Which kind of surface the plugin draws into. Negotiated via get_api(); a
// plugin supports exactly one.
enum {
   // 2D CPU framebuffer. Pixels are packed 0x00RRGGBB (little-endian: B,G,R,x),
   // one uint32 per pixel. The host reads the buffer (see get_framebuffer)
   // after each render().
   CLAP_SURFACE_API_FRAMEBUFFER = 0,

   // GLES 3.0 / WebGL2. Before render(), the host makes a context current and
   // binds the target framebuffer (FBO 0 means "the surface"). The plugin
   // issues GL calls during render(). No pixel buffer is exchanged.
   CLAP_SURFACE_API_GLES3 = 1,

   // WebGPU (standard webgpu.h / WGSL). The host owns the WGPUDevice, WGPUQueue
   // and the presentable surface; the plugin imports the "webgpu" wasm module:
   // the webgpu.h entry points (descriptors marshaled by the host) plus four
   // host accessors — wgpu_get_device(), wgpu_get_queue(),
   // wgpu_surface_get_current_view(), wgpu_surface_format().
   // WebGPU objects are uint32 handles: 0 = null; 1 = device, 2 = queue and
   // 3 = the current frame's surface texture view are reserved host-owned ids
   // (releasing them is a no-op; the view is only valid during render()).
   // The plugin encodes and submits during render(); the host presents after
   // render() returns. No pixel buffer is exchanged.
   CLAP_SURFACE_API_WEBGPU = 2,
};

// Describes the 2D framebuffer, valid only for CLAP_SURFACE_API_FRAMEBUFFER
// and only immediately after render() returns (the pointer may move if the
// plugin resizes on a later frame).
typedef struct clap_surface_framebuffer {
   const void *data;   // first pixel, in plugin address space
   uint32_t    width;  // pixels
   uint32_t    height; // pixels
   uint32_t    stride; // bytes per row (>= width * 4)
} clap_surface_framebuffer_t;

// Pointer button bitmask (matches common conventions).
enum {
   CLAP_SURFACE_BUTTON_LEFT   = 1 << 0,
   CLAP_SURFACE_BUTTON_RIGHT  = 1 << 1,
   CLAP_SURFACE_BUTTON_MIDDLE = 1 << 2,
};

typedef struct clap_plugin_surface {
   // Returns the surface api the plugin wants (one of CLAP_SURFACE_API_*).
   // Called after clap_plugin_gui->create() with CLAP_WINDOW_API_SURFACE.
   // [main-thread]
   uint32_t(CLAP_ABI *get_api)(const clap_plugin_t *plugin);

   // Draws one frame.
   //   time_ms:  monotonic time since gui create, milliseconds
   //   delta_ms: time since the previous render(), milliseconds
   // For CLAP_SURFACE_API_GLES3 the host has made a context current and bound
   // the target FBO before the call. For CLAP_SURFACE_API_FRAMEBUFFER the
   // plugin fills its own buffer, which the host then fetches via
   // get_framebuffer().
   // [main-thread]
   void(CLAP_ABI *render)(const clap_plugin_t *plugin, double time_ms, double delta_ms);

   // Fills `out` with the current 2D framebuffer. Only valid for
   // CLAP_SURFACE_API_FRAMEBUFFER, called by the host right after render().
   // Returns false if unavailable.
   // [main-thread]
   bool(CLAP_ABI *get_framebuffer)(const clap_plugin_t         *plugin,
                                   clap_surface_framebuffer_t *out);

   // Pointer moved / button state changed. `id` is 0 for the mouse and 1+ for
   // touch points. x,y are in surface (logical) pixels; buttons is a
   // CLAP_SURFACE_BUTTON_* bitmask of currently-held buttons.
   // [main-thread]
   void(CLAP_ABI *pointer)(const clap_plugin_t *plugin,
                           uint32_t             id,
                           int32_t              x,
                           int32_t              y,
                           uint32_t             buttons);

   // A pointer left the surface (mouse-leave / touch-end). `id` as above.
   // [main-thread]
   void(CLAP_ABI *pointer_leave)(const clap_plugin_t *plugin, uint32_t id);

   // Key pressed (down=true) or released (down=false). `keycode` is a USB HID
   // usage code; `modifiers` is host-defined (draft: to be specified).
   // [main-thread]
   void(CLAP_ABI *key)(const clap_plugin_t *plugin,
                       uint32_t             keycode,
                       uint32_t             modifiers,
                       bool                 down);

   // Wheel / trackpad scroll at x,y (surface pixels); dx,dy in logical units.
   // [main-thread]
   void(CLAP_ABI *scroll)(const clap_plugin_t *plugin,
                          int32_t              x,
                          int32_t              y,
                          double               dx,
                          double               dy);
} clap_plugin_surface_t;

typedef struct clap_host_surface {
   // Ask the host to schedule another render() (e.g. for an animation). The
   // host may coalesce requests and paints at its own cadence (typically
   // display refresh). Without this, the host still repaints on resize/damage.
   // [thread-safe]
   void(CLAP_ABI *request_frame)(const clap_host_t *host);
} clap_host_surface_t;

#ifdef __cplusplus
}
#endif
