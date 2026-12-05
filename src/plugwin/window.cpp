#include "window.hpp"

#include <cassert>
#include <cstdio>
#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/imgui.h>
#include <mutex>
#include <pugl/pugl.h>
#include <pugl/stub.h>

#include "gfx.hpp"

#ifdef GFX_D3D11
#    define WIN32_LEAN_AND_MEAN
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    include <d3d11.h>
#    include <dxgi1_2.h>
#    include <windows.h>
#    include <windowsx.h>

// #pragma comment (lib, "d3d11.lib")
// #pragma comment (lib, "dxgi.lib")
// #pragma comment (lib, "dwmapi.lib")
#elif defined(GFX_OPENGL)
#    include <pugl/gl.h>
#else
#    error "no graphics backend chosen!"
#endif

// on win32, puglUpdate does not need to be called since
// win32's event handler system works with plugin windows quite easily
// as the philosophy is every element is a "Window" - the main window
// is just a special type of window.
//
// but on other platforms, a window is a window only, so i can't hook
// into the main process' update loop just by having a window parented
// to it. So in this case, puglUpdate does need to be called at a regular
// interval. clap does have timer support, but I've decided to do this in
// a event loop thread just in case the host supports guis but not timers,
// or the timer precision is horrible (minimum precision is 30 Hz)
#ifndef _WIN32
#    define PUGL_UPDATE_IN_THREAD
#    include <chrono>
#    include <mutex>
#    include <thread>

static std::thread *ui_update_thread = nullptr;
static bool stop_update_thread = false;
static std::mutex thread_mutex;

#    define MUTEX_GUARD std::lock_guard mutex_guard(thread_mutex)
#else
#    define MUTEX_GUARD
#endif

static constexpr char WORLD_CLASS_NAME[] = "BeepBoxPluginWindow";

static PuglWorld *g_pugl_world;
static int g_window_count = 0;
static std::mutex g_window_count_mutex;

#define PUGL_VIEW(WINDOW) (PuglView *)((WINDOW)->platform_handle)
#define PUGL_VIEW_REF(WINDOW) (PuglView **)(&(WINDOW)->platform_handle)

using namespace plugwin;

struct plugwin::_window_impl {
    static PuglStatus handle_pugl_event(::window *window,
                                        const PuglEvent *raw_event);
};

static void platform_setup() {
    // initialize pugl
    g_pugl_world = puglNewWorld(PUGL_MODULE, 0);
    puglSetWorldString(g_pugl_world, PUGL_CLASS_NAME, WORLD_CLASS_NAME);

    gfx::setup_world();
}

static void platform_shutdown() {
#ifdef PUGL_UPDATE_IN_THREAD
    if (ui_update_thread) {
        {
            MUTEX_GUARD;
            stop_update_thread = true;
        }
        ui_update_thread->join();

        delete ui_update_thread;

        stop_update_thread = false;
        ui_update_thread = nullptr;
    }
#endif

    gfx::shutdown_world();

    puglFreeWorld(g_pugl_world);
    g_pugl_world = nullptr;
}

static plugwin::key pugl_key(uint32_t k) {
    if (k >= 'A' && k <= 'Z') {
        return (plugwin::key)((int)(k - 'A') + (int)plugwin::KEY_A);
    }

    if (k >= '0' && k <= '9') {
        return (plugwin::key)((int)(k - '0') + (int)plugwin::KEY_BACKSPACE);
    }

    switch (k) {
    case PUGL_KEY_BACKSPACE:
        return plugwin::KEY_BACKSPACE;
    case PUGL_KEY_TAB:
        return plugwin::KEY_TAB;
    case PUGL_KEY_ENTER:
        return plugwin::KEY_ENTER;
    case PUGL_KEY_SHIFT_L:
        return plugwin::KEY_LEFT_SHIFT;
    case PUGL_KEY_CTRL_L:
        return plugwin::KEY_LEFT_CONTROL;
    case PUGL_KEY_ALT_L:
        return plugwin::KEY_LEFT_ALT;
    case PUGL_KEY_SHIFT_R:
        return plugwin::KEY_RIGHT_SHIFT;
    case PUGL_KEY_CTRL_R:
        return plugwin::KEY_RIGHT_CONTROL;
    case PUGL_KEY_ALT_R:
        return plugwin::KEY_RIGHT_ALT;
    case PUGL_KEY_CAPS_LOCK:
        return plugwin::KEY_CAPS_LOCK;
    case PUGL_KEY_ESCAPE:
        return plugwin::KEY_ESCAPE;
    case PUGL_KEY_SPACE:
        return plugwin::KEY_SPACE;
    case PUGL_KEY_PAGE_UP:
        return plugwin::KEY_PAGE_UP;
    case PUGL_KEY_PAGE_DOWN:
        return plugwin::KEY_PAGE_DOWN;
    case PUGL_KEY_END:
        return plugwin::KEY_END;
    case PUGL_KEY_HOME:
        return plugwin::KEY_HOME;
    case PUGL_KEY_LEFT:
        return plugwin::KEY_LEFT;
    case PUGL_KEY_UP:
        return plugwin::KEY_UP;
    case PUGL_KEY_RIGHT:
        return plugwin::KEY_RIGHT;
    case PUGL_KEY_DOWN:
        return plugwin::KEY_DOWN;
    case PUGL_KEY_PRINT_SCREEN:
        return plugwin::KEY_PRINT_SCREEN;
    case PUGL_KEY_DELETE:
        return plugwin::KEY_DELETE;
    case PUGL_KEY_SUPER_L:
        return plugwin::KEY_LEFT_SUPER;
    case PUGL_KEY_SUPER_R:
        return plugwin::KEY_RIGHT_SUPER;

    default:
        return plugwin::KEY_NONE;

        // VK_NUMPAD*, VK_MULTIPLY, VK_ADD, VK_SUBTRACT, VK_DECIMAL, VK_DIVIDE
        // VK_F*
        // VK_NUMLOCK, VK_SCROLL
    }
}

void plugwin::window::setup_graphics() {
    // initialize imgui context
    ImGuiContext *ctx = ImGui::CreateContext();
    imgui_ctx = ctx;
    ImGui::SetCurrentContext(ctx);

    ImGui::GetIO().IniFilename = nullptr;

    plugwin::window_event ev;
    ev.type = plugwin::window_event::REALIZE;
    event(ev);

    gfx::realize_window(this);
}

void plugwin::window::shutdown_graphics() {
    plugwin::window_event ev;
    ev.type = plugwin::window_event::UNREALIZE;
    event(ev);

    gfx::shutdown_window(this);

    if (imgui_ctx) {
        ImGui::DestroyContext(imgui_ctx);
        imgui_ctx = nullptr;
    }
}

// opening a link with ImGui causes the program to crash i think?
// but for some reason when i added this it fixed the issue. What.
static bool debounce = false;
class DebounceHandle {
  public:
    DebounceHandle() { debounce = true; }
    ~DebounceHandle() { debounce = false; }
};

PuglStatus _window_impl::handle_pugl_event(::window *window,
                                           const PuglEvent *raw_event) {
    if (debounce) return PUGL_SUCCESS;
    DebounceHandle _;
    plugwin::window_event event = {};

    if (window->imgui_ctx) {
        ImGui::SetCurrentContext(window->imgui_ctx);
    }

    switch (raw_event->type) {
    case PUGL_REALIZE:
        window->setup_graphics();
        break;

    case PUGL_UNREALIZE:
        window->shutdown_graphics();
        break;

    case PUGL_MOTION:
        event.type = plugwin::window_event::MOUSE_MOVE;
        event.x = (int)raw_event->motion.x;
        event.y = (int)raw_event->motion.y;
        window->event(event);
        break;

    case PUGL_BUTTON_PRESS:
        event.type = plugwin::window_event::MOUSE_DOWN;
        event.button = raw_event->button.button;
        event.x = raw_event->button.x;
        event.y = raw_event->button.y;
        window->event(event);
        break;

    case PUGL_BUTTON_RELEASE:
        event.type = plugwin::window_event::MOUSE_UP;
        event.button = raw_event->button.button;
        event.x = raw_event->button.x;
        event.y = raw_event->button.y;
        window->event(event);
        break;

    case PUGL_SCROLL:
        event.type = plugwin::window_event::MOUSE_WHEEL;
        event.x = (int)raw_event->scroll.dx;
        event.y = (int)raw_event->scroll.dy;
        window->event(event);
        break;

    case PUGL_KEY_PRESS:
        event.type = plugwin::window_event::KEY_DOWN;
        event.key = pugl_key(raw_event->key.key);

        if (event.key != plugwin::KEY_NONE) window->event(event);
        break;

    case PUGL_KEY_RELEASE:
        event.type = plugwin::window_event::KEY_UP;
        event.key = pugl_key(raw_event->key.key);

        if (event.key != plugwin::KEY_NONE) window->event(event);
        break;

    case PUGL_TIMER:
        if (raw_event->timer.id == 0) {
            event.type = plugwin::window_event::IDLE;
            window->event(event);
        }
        break;

    case PUGL_EXPOSE: {
        for (int i = 0; i <= window->redraw_counter; i++) {
            // call ImGui new frame
            gfx::begin_frame(window);

            double scale_fac = (float)window->display_scale;

            ImGuiIO &io = ImGui::GetIO();
            io.DisplaySize.x = window->width;
            io.DisplaySize.y = window->height;
            io.DisplayFramebufferScale = ImVec2(scale_fac, scale_fac);
            ImGui::NewFrame();

            // then, the window callback
            window->draw();

            // render the ImGui frame
            ImGui::Render();
            gfx::end_frame(window);
        }

        window->redraw_counter = 0;
    }

    default:
        break;
    }

    return PUGL_SUCCESS;
}

plugwin::window::window(int width, int height, const char *name) {
    this->width = width;
    this->height = height;

    const auto event_func = [](PuglView *view, const PuglEvent *raw_event) {
        ::window *window = (::window *)puglGetHandle(view);
        return _window_impl::handle_pugl_event(window, raw_event);
    };

    // initialize pugl if not yet done
    {
        std::lock_guard<std::mutex> lock(g_window_count_mutex);
        if (g_window_count++ == 0) platform_setup();
    }

    MUTEX_GUARD;
    PuglView *view = *PUGL_VIEW_REF(this) = puglNewView(g_pugl_world);
    puglSetHandle(view, this);
    puglSetSizeHint(view, PUGL_DEFAULT_SIZE, width, height);
    puglSetViewHint(view, PUGL_RESIZABLE, false);
    puglSetEventFunc(view, event_func);

    gfx::setup_window(this);
}

plugwin::window::~window() {
    // timers don't automatically destory themselves
    // when the view it's associated with gets freed?
    // strange.
    // (was causing a segfault)
    puglStopTimer(PUGL_VIEW(this), 0);

    if (PUGL_VIEW(this)) {
        MUTEX_GUARD;
        puglFreeView(PUGL_VIEW(this));
    }

    // deinitialize pugl if this was the last window
    {
        std::lock_guard<std::mutex> lock(g_window_count_mutex);
        if (--g_window_count == 0) platform_shutdown();
    }
}

bool window::realize() {
    if (is_realized) return true;

    double scale = puglGetScaleFactor(PUGL_VIEW(this));
    display_scale = scale;
    puglSetSizeHint(PUGL_VIEW(this), PUGL_DEFAULT_SIZE,
                    (unsigned int)(width * scale),
                    (unsigned int)(height * scale));

    PuglStatus status = puglRealize(PUGL_VIEW(this));
    if (status) {
        fprintf(stderr, "Error realizing view (%s\n)", puglStrerror(status));
        return false;
    }
    is_realized = true;

    puglStartTimer(PUGL_VIEW(this), 0, 1.0 / 60.0);

    // set up ui update thread if needed
#ifdef PUGL_UPDATE_IN_THREAD
    if (!ui_update_thread) {
        ui_update_thread = new std::thread([] {
            while (true) {
                {
                    MUTEX_GUARD;
                    if (stop_update_thread) break;

                    puglUpdate(g_pugl_world, 0.0);
                }

                std::this_thread::sleep_for(std::chrono::microseconds(8333));
            }
        });
    }
#endif

    return true;
}

window::point window::get_position() const {
    PuglPoint point =
        puglGetPositionHint(PUGL_VIEW(this), PUGL_CURRENT_POSITION);
    return {.x = point.x, .y = point.y};
}

bool window::is_floating() const {
    // note: puglGetParent returns NULL if unrealized
    return (void *)puglGetParent(PUGL_VIEW(this)) == nullptr;
}

bool window::set_parent(void *new_parent) {
    if (is_realized) return false;

    MUTEX_GUARD;
    return puglSetParent(PUGL_VIEW(this), (PuglNativeView)new_parent) ==
           PUGL_SUCCESS;
}

bool window::set_transient_parent(void *new_parent) {
    if (is_realized) return false;

    MUTEX_GUARD;
    return puglSetTransientParent(PUGL_VIEW(this),
                                  (PuglNativeView)new_parent) == PUGL_SUCCESS;
}

bool window::set_visible(bool visible) {
    MUTEX_GUARD;

    if (visible) {
        if (!realize()) {
            return false;
        }

        return puglShow(PUGL_VIEW(this), PUGL_SHOW_RAISE) == PUGL_SUCCESS;
    } else {
        return puglHide(PUGL_VIEW(this)) == PUGL_SUCCESS;
    }
}

bool window::set_title(const char *title) {
    MUTEX_GUARD;
    assert(PUGL_VIEW(this));
    if (!PUGL_VIEW(this)) return false;

    return puglSetViewString(PUGL_VIEW(this), PUGL_WINDOW_TITLE, title) ==
           PUGL_SUCCESS;
}

void window::request_redraw(int extra_frames) {
    puglObscureView(PUGL_VIEW(this));
    redraw_counter = extra_frames;
}