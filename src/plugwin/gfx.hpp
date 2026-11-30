#pragma once
#include <cstdint>
#include <imgui/imgui.h>

namespace plugwin {

struct window; // forward declaration of window type declared in window.hpp

namespace gfx {

struct window_data;
typedef void texture;

void setup_world();
void shutdown_world();

// set up the pugl backend + api-specific stuff for a window
// before realization
void setup_window(window *window);

// set up graphics resources for realization
void realize_window(window *window);

// unrealize the window
void shutdown_window(window *window);

void begin_frame(window *window);
void end_frame(window *window);

// create a texture from RGBA8 pixel data. returns nullptr on error.
texture *create_texture(uint8_t *data, int width, int height);

// free previously created texture
void destroy_texture(texture *texture);

ImTextureID imgui_texture_id(texture *texture);

} // namespace gfx
} // namespace plugwin