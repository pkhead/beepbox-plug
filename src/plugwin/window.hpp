#pragma once
#include <imgui/imgui.h>

#include "gfx.hpp"

#ifdef _WIN32
#define PLUGWIN_API_WIN32
#elif defined(__APPLE__)
#define PLUGWIN_API_COCOA
#else
#define PLUGWIN_API_X11
#endif

namespace plugwin {

enum key {
    KEY_NONE = 0,
    KEY_SPACE = 32,
    KEY_APOSTROPHE = 39,
    KEY_COMMA = 44,
    KEY_MINUS = 45,
    KEY_PERIOD = 46,
    KEY_SLASH = 47,
    KEY_ZERO = 48,
    KEY_ONE = 49,
    KEY_TWO = 50,
    KEY_THREE = 51,
    KEY_FOUR = 52,
    KEY_FIVE = 53,
    KEY_SIX = 54,
    KEY_SEVEN = 55,
    KEY_EIGHT = 56,
    KEY_NINE = 57,
    KEY_SEMICOLON = 59,
    KEY_EQUAL = 61,
    KEY_A = 65,
    KEY_B = 66,
    KEY_C = 67,
    KEY_D = 68,
    KEY_E = 69,
    KEY_F = 70,
    KEY_G = 71,
    KEY_H = 72,
    KEY_I = 73,
    KEY_J = 74,
    KEY_K = 75,
    KEY_L = 76,
    KEY_M = 77,
    KEY_N = 78,
    KEY_O = 79,
    KEY_P = 80,
    KEY_Q = 81,
    KEY_R = 82,
    KEY_S = 83,
    KEY_T = 84,
    KEY_U = 85,
    KEY_V = 86,
    KEY_W = 87,
    KEY_X = 88,
    KEY_Y = 89,
    KEY_Z = 90,
    KEY_LEFT_BRACKET = 91,
    KEY_BACKSLASH = 92,
    KEY_RIGHT_BRACKET = 93,
    KEY_GRAVE_ACCENT = 96,
    KEY_WORLD1 = 161,
    KEY_WORLD2 = 162,
    KEY_ESCAPE = 256,
    KEY_ENTER = 257,
    KEY_TAB = 258,
    KEY_BACKSPACE = 259,
    KEY_INSERT = 260,
    KEY_DELETE = 261,
    KEY_RIGHT = 262,
    KEY_LEFT = 263,
    KEY_DOWN = 264,
    KEY_UP = 265,
    KEY_PAGE_UP = 266,
    KEY_PAGE_DOWN = 267,
    KEY_HOME = 268,
    KEY_END = 269,
    KEY_CAPS_LOCK = 280,
    KEY_SCROLL_LOCK = 281,
    KEY_NUM_LOCK = 282,
    KEY_PRINT_SCREEN = 283,
    KEY_PAUSE = 284,
    KEY_F1 = 290,
    KEY_F2 = 291,
    KEY_F3 = 292,
    KEY_F4 = 293,
    KEY_F5 = 294,
    KEY_F6 = 295,
    KEY_F7 = 296,
    KEY_F8 = 297,
    KEY_F9 = 298,
    KEY_F10 = 299,
    KEY_F11 = 300,
    KEY_F12 = 301,
    KEY_F13 = 302,
    KEY_F14 = 303,
    KEY_F15 = 304,
    KEY_F16 = 305,
    KEY_F17 = 306,
    KEY_F18 = 307,
    KEY_F19 = 308,
    KEY_F20 = 309,
    KEY_F21 = 310,
    KEY_F22 = 311,
    KEY_F23 = 312,
    KEY_F24 = 313,
    KEY_F25 = 314,
    KEY_KP0 = 320,
    KEY_KP1 = 321,
    KEY_KP2 = 322,
    KEY_KP3 = 323,
    KEY_KP4 = 324,
    KEY_KP5 = 325,
    KEY_KP6 = 326,
    KEY_KP7 = 327,
    KEY_KP8 = 328,
    KEY_KP9 = 329,
    KEY_KP_DECIMAL = 330,
    KEY_KP_DIVIDE = 331,
    KEY_KP_MULTIPLY = 332,
    KEY_KP_SUBTRACT = 333,
    KEY_KP_ADD = 334,
    KEY_KP_ENTER = 335,
    KEY_KP_EQUAL = 336,
    KEY_LEFT_SHIFT = 340,
    KEY_LEFT_CONTROL = 341,
    KEY_LEFT_ALT = 342,
    KEY_LEFT_SUPER = 343,
    KEY_RIGHT_SHIFT = 344,
    KEY_RIGHT_CONTROL = 345,
    KEY_RIGHT_ALT = 346,
    KEY_RIGHT_SUPER = 347,
    KEY_MENU = 348,
};

struct window_event {
    enum type {
        MOUSE_DOWN,
        MOUSE_UP,
        MOUSE_MOVE,
        MOUSE_WHEEL,
        KEY_DOWN,
        KEY_UP,

        REALIZE,
        UNREALIZE,
        IDLE,
    } type;

    union {
        int button;
        plugwin::key key;
    };

    int x;
    int y;
};

struct _window_impl;

class window {
  public:
    struct point { int x, y; };

    window(int width, int height, const char *name);
    ~window();

    virtual void event(window_event event) = 0;
    virtual void draw() = 0;

    inline int get_width() const { return width; }
    inline int get_height() const { return height; };
    inline double get_display_scale() const { return display_scale; }
    point get_position() const;
    bool is_floating() const;

    bool set_visible(bool visible);
    bool set_title(const char *title);
    bool set_parent(void *parent_handle);
    bool set_transient_parent(void *parent_handle);
    void request_redraw(int extra_frames = 0);

  protected:
    ImGuiContext *imgui_ctx = nullptr;

  private:
    void *platform_handle = nullptr;
    bool is_realized = false;

    int width;
    int height;
    double display_scale = 0.0;

    gfx::window_data *gfx_data = nullptr;

    int redraw_counter = 0;

    void setup_graphics();
    void shutdown_graphics();
    // PuglStatus handle_pugl_event(const PuglEvent *raw_event);
    bool realize();

    friend struct _window_impl;
    friend void gfx::setup_window(window *window);
    friend void gfx::realize_window(window *window);
    friend void gfx::shutdown_window(window *window);
    friend void gfx::begin_frame(window *window);
    friend void gfx::end_frame(window *window);
};

} // namespace plugwin