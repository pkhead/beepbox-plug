#include "window.hpp"

#include <imgui/imgui.h>

#include "../util.hpp"
#include "instr_interface.hpp"

// #include "plugin_controller.hpp"
// #include "gfx.hpp"
// #include "exstate_alloc.hpp"

#define GUI_DEFAULT_WIDTH 240
#define GUI_DEFAULT_HEIGHT 360
#define GUI_RATIO_X 2
#define GUI_RATIO_Y 3

using namespace bbxplug::gui;

// clang-format off
static const uint8_t left_arrow_symbol[] = {
    0b000000,
    0b000000,
    0b001000,
    0b010000,
    0b111111,
    0b010000,
    0b001000,
    0b000000,
    0b000000,
    0b000000,
    0b000000,
    0b000000,
};

static const uint8_t right_arrow_symbol[] = {
    0b000000,
    0b000000,
    0b000100,
    0b000010,
    0b111111,
    0b000010,
    0b000100,
    0b000000,
    0b000000,
    0b000000,
    0b000000,
    0b000000,
};

static const uint8_t feedback_symbol[] = {
    0b000000,
    0b000000,
    0b101110,
    0b110001,
    0b111001,
    0b000001,
    0b010001,
    0b001110,
    0b000000,
    0b000000,
    0b000000,
    0b000000,
};

static const uint16_t lr_arrow_symbol[] = {
    0b0000000000000,
    0b0000000000000,
    0b0001000000100,
    0b0010000000010,
    0b0111111111111,
    0b0010000000010,
    0b0001000000100,
    0b0000000000000,
    0b0000000000000,
    0b0000000000000,
    0b0000000000000,
    0b0000000000000,
};
// clang-format on

window::window(const clap_plugin_t *plugin, const clap_host_t *host,
               audio::device *inst, bbxs_context_s *bb_context)
    : plugwin::window(GUI_DEFAULT_WIDTH, GUI_DEFAULT_HEIGHT, "BeepBox"),
      controller(host, inst, bb_context), clap_host(host) {
    controller.sync_plugin_state();
    interface = new instr_interface(&controller, this);
    // gui->control.popupContextMenu = params->show_context_menu;
    // gui->control.pluginUserdata = params->userdata;
}

window::~window() {
    delete interface;
}

#define GET_PIXEL(x, y) (((y) * width) + (x)) * 4
static void symbol_patch(unsigned char *pixels, int width, int height,
                         void *userdata) {
    int *idList = (int *)userdata;

    ImGuiIO &io = ImGui::GetIO();

#define CREATE_SIZE(SYMBOL, INDEX, WIDTH, HEIGHT)                              \
    rect = io.Fonts->GetCustomRectByIndex(idList[INDEX]);                      \
    for (int y = 0; y < HEIGHT; y++) {                                         \
        for (int x = 0; x < WIDTH; x++) {                                      \
            int pixIndex = GET_PIXEL(rect->X + x, rect->Y + y);                \
                                                                               \
            pixels[pixIndex] = 255;                                            \
            pixels[pixIndex + 1] = 255;                                        \
            pixels[pixIndex + 2] = 255;                                        \
            pixels[pixIndex + 3] =                                             \
                ((SYMBOL[y] >> ((WIDTH - 1) - x)) & 1) ? 255 : 0;              \
        }                                                                      \
    }
#define CREATE(SYMBOL, INDEX) CREATE_SIZE(SYMBOL, INDEX, 6, 12)

    // left arrow
    ImFontAtlasCustomRect *rect;
    CREATE(left_arrow_symbol, 0);
    CREATE(right_arrow_symbol, 1);
    CREATE(feedback_symbol, 2);
    CREATE_SIZE(lr_arrow_symbol, 3, 13, 12);

#undef CREATE_SIZE
#undef CREATE
}

void window::setup_graphics() {
    // patch symbols to font atlas
    ImGuiIO &io = ImGui::GetIO();

    ImFont *font = io.Fonts->AddFontDefault();

    int glyphIds[4];
    glyphIds[0] = io.Fonts->AddCustomRectFontGlyph(
        font, 0x2190, 6, 12, 7.f, ImVec2(0.f, 2.f)); // left arrow
    glyphIds[1] = io.Fonts->AddCustomRectFontGlyph(
        font, 0x2192, 6, 12, 7.f, ImVec2(0.f, 2.f)); // right arrow
    glyphIds[2] = io.Fonts->AddCustomRectFontGlyph(
        font, 0x27F2, 6, 12, 7.f, ImVec2(0.f, 2.f)); // loop symbol
    glyphIds[3] = io.Fonts->AddCustomRectFontGlyph(
        font, 0x2194, 13, 12, 14.f, ImVec2(0.f, 2.f)); // <-> symbol
    io.Fonts->Build();

    uint8_t *pixels;
    int width;
    int height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    symbol_patch(pixels, width, height, (void *)glyphIds);
}

static ImGuiKey key_to_imgui(plugwin::key key) {
    switch (key) {
        // clang-format off
        case plugwin::KEY_LEFT: return ImGuiKey_LeftArrow;
        case plugwin::KEY_RIGHT: return ImGuiKey_RightArrow;
        case plugwin::KEY_UP: return ImGuiKey_UpArrow;
        case plugwin::KEY_DOWN: return ImGuiKey_DownArrow;
        case plugwin::KEY_PAGE_UP: return ImGuiKey_PageUp;
        case plugwin::KEY_PAGE_DOWN: return ImGuiKey_PageDown;
        case plugwin::KEY_HOME: return ImGuiKey_Home;
        case plugwin::KEY_END: return ImGuiKey_End;
        case plugwin::KEY_INSERT: return ImGuiKey_Insert;
        case plugwin::KEY_DELETE: return ImGuiKey_Delete;
        case plugwin::KEY_BACKSPACE: return ImGuiKey_Backspace;
        case plugwin::KEY_SPACE: return ImGuiKey_Space;
        case plugwin::KEY_ENTER: return ImGuiKey_Enter;
        case plugwin::KEY_ESCAPE: return ImGuiKey_Escape;
        case plugwin::KEY_LEFT_CONTROL: return ImGuiKey_LeftCtrl;
        case plugwin::KEY_LEFT_SHIFT: return ImGuiKey_LeftShift;
        case plugwin::KEY_LEFT_ALT: return ImGuiKey_LeftAlt;
        case plugwin::KEY_LEFT_SUPER: return ImGuiKey_LeftSuper;
        case plugwin::KEY_RIGHT_CONTROL: return ImGuiKey_RightCtrl;
        case plugwin::KEY_RIGHT_SHIFT: return ImGuiKey_RightShift;
        case plugwin::KEY_RIGHT_ALT: return ImGuiKey_RightAlt;
        case plugwin::KEY_RIGHT_SUPER: return ImGuiKey_RightSuper;
        case plugwin::KEY_ZERO: return ImGuiKey_0;
        case plugwin::KEY_ONE: return ImGuiKey_1;
        case plugwin::KEY_TWO: return ImGuiKey_2;
        case plugwin::KEY_THREE: return ImGuiKey_3;
        case plugwin::KEY_FOUR: return ImGuiKey_4;
        case plugwin::KEY_FIVE: return ImGuiKey_5;
        case plugwin::KEY_SIX: return ImGuiKey_6;
        case plugwin::KEY_SEVEN: return ImGuiKey_7;
        case plugwin::KEY_EIGHT: return ImGuiKey_8;
        case plugwin::KEY_NINE: return ImGuiKey_9;
        case plugwin::KEY_A: return ImGuiKey_A;
        case plugwin::KEY_B: return ImGuiKey_B;
        case plugwin::KEY_C: return ImGuiKey_C;
        case plugwin::KEY_D: return ImGuiKey_D;
        case plugwin::KEY_E: return ImGuiKey_E;
        case plugwin::KEY_F: return ImGuiKey_F;
        case plugwin::KEY_G: return ImGuiKey_G;
        case plugwin::KEY_H: return ImGuiKey_H;
        case plugwin::KEY_I: return ImGuiKey_I;
        case plugwin::KEY_J: return ImGuiKey_J;
        case plugwin::KEY_K: return ImGuiKey_K;
        case plugwin::KEY_L: return ImGuiKey_L;
        case plugwin::KEY_M: return ImGuiKey_M;
        case plugwin::KEY_N: return ImGuiKey_N;
        case plugwin::KEY_O: return ImGuiKey_O;
        case plugwin::KEY_P: return ImGuiKey_P;
        case plugwin::KEY_Q: return ImGuiKey_Q;
        case plugwin::KEY_R: return ImGuiKey_R;
        case plugwin::KEY_S: return ImGuiKey_S;
        case plugwin::KEY_T: return ImGuiKey_T;
        case plugwin::KEY_U: return ImGuiKey_U;
        case plugwin::KEY_V: return ImGuiKey_V;
        case plugwin::KEY_W: return ImGuiKey_W;
        case plugwin::KEY_X: return ImGuiKey_X;
        case plugwin::KEY_Y: return ImGuiKey_Y;
        case plugwin::KEY_Z: return ImGuiKey_Z;
        case plugwin::KEY_APOSTROPHE: return ImGuiKey_Apostrophe;
        case plugwin::KEY_COMMA: return ImGuiKey_Comma;
        case plugwin::KEY_MINUS: return ImGuiKey_Minus;
        case plugwin::KEY_PERIOD: return ImGuiKey_Period;
        case plugwin::KEY_SLASH: return ImGuiKey_Slash;
        case plugwin::KEY_SEMICOLON: return ImGuiKey_Semicolon;
        case plugwin::KEY_EQUAL: return ImGuiKey_Equal;
        case plugwin::KEY_LEFT_BRACKET: return ImGuiKey_LeftBracket;
        case plugwin::KEY_BACKSLASH: return ImGuiKey_Backslash;
        case plugwin::KEY_RIGHT_BRACKET: return ImGuiKey_RightBracket;
        case plugwin::KEY_GRAVE_ACCENT: return ImGuiKey_GraveAccent;
        case plugwin::KEY_CAPS_LOCK: return ImGuiKey_CapsLock;
        case plugwin::KEY_SCROLL_LOCK: return ImGuiKey_ScrollLock;
        case plugwin::KEY_NUM_LOCK: return ImGuiKey_NumLock;
        case plugwin::KEY_PRINT_SCREEN: return ImGuiKey_PrintScreen;
        default: return ImGuiKey_None;
        // clang-format on
    }
}

void window::event(plugwin::window_event ev) {
    ImGuiIO &io = ImGui::GetIO();

    switch (ev.type) {
    case plugwin::window_event::MOUSE_MOVE: {
        double scl = get_display_scale();
        io.AddMousePosEvent((float)(ev.x / scl), (float)(ev.y / scl));
        request_redraw();
        break;
    }

    case plugwin::window_event::MOUSE_DOWN:
        io.AddMouseButtonEvent(ev.button, true);
        request_redraw();
        break;

    case plugwin::window_event::MOUSE_UP:
        io.AddMouseButtonEvent(ev.button, false);

        // recalculate the frame two more times after releasing the button
        // as imgui sometimes defers actions to the next frame.
        // (and then wait an extra frame in case layout changed from this
        // action, in which case it will fix the scroll position on the frame
        // afterwards)
        request_redraw(2);
        break;

    case plugwin::window_event::MOUSE_WHEEL:
        io.AddMouseWheelEvent((float)ev.x, (float)ev.y);
        request_redraw();
        break;

    case plugwin::window_event::KEY_DOWN:
        io.AddKeyEvent(key_to_imgui(ev.key), true);
        request_redraw();
        break;

    case plugwin::window_event::KEY_UP:
        io.AddKeyEvent(key_to_imgui(ev.key), false);
        request_redraw();
        break;

    case plugwin::window_event::REALIZE:
        setup_graphics();

        // request extra frame, since the ImGui menu bar does not appear
        // on the first ever frame
        request_redraw(1);
        break;

    case plugwin::window_event::UNREALIZE:
        // closeGraphics(window);
        break;

    case plugwin::window_event::IDLE:
        if (controller.idle())
            request_redraw();
        break;
    }

    interface->event(ev);
}

void window::draw() { interface->draw(); }

void window::update_color(clap_color_t color) {
    if (color.alpha == 0) {
        interface->use_custom_color = false;
    } else {
        interface->use_custom_color = true;
        interface->custom_color =
            util::color((float)color.red / 255.f, (float)color.green / 255.f,
                        (float)color.blue / 255.f);
    }
}

void window::show_host_context_menu(int pos_x, int pos_y, param_id param) {
    auto host_context_menu =
        (const clap_host_context_menu_t *)clap_host->get_extension(
            clap_host, CLAP_EXT_CONTEXT_MENU);
    if (!host_context_menu) return;

    if (host_context_menu->can_popup(clap_host)) {
        clap_context_menu_target_t target = {
            .kind = CLAP_CONTEXT_MENU_TARGET_KIND_PARAM,
            .id = param,
        };

        if (is_floating()) {
            auto window_pos = get_position();
            pos_x += window_pos.x;
            pos_y += window_pos.y;
        }

        host_context_menu->popup(clap_host, &target, 0, pos_x, pos_y);
    }
}