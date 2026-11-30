#include <cassert>
#include <cstdint>
#include <cstdio>
#include <imgui/backends/imgui_impl_opengl3.h>
#include <imgui/imgui.h>
#include <pugl/gl.h>

#include "gfx.hpp"
#include "window.hpp"

using namespace plugwin;

void gfx::setup_world() {}
void gfx::shutdown_world() {}

void gfx::setup_window(::window *window) {
    PuglView *view = (PuglView *)window->platform_handle;
    puglSetBackend(view, puglGlBackend());

    puglSetViewHint(view, PUGL_CONTEXT_VERSION_MAJOR, 3);
    puglSetViewHint(view, PUGL_CONTEXT_VERSION_MINOR, 3);
    puglSetViewHint(view, PUGL_CONTEXT_PROFILE, PUGL_OPENGL_CORE_PROFILE);
    puglSetViewHint(view, PUGL_SWAP_INTERVAL, 0);
}

void gfx::realize_window(::window *window) {
    ImGui_ImplOpenGL3_Init("#version 330 core");
}

void gfx::shutdown_window(::window *window) { ImGui_ImplOpenGL3_Shutdown(); }

void gfx::begin_frame(::window *window) { ImGui_ImplOpenGL3_NewFrame(); }

void gfx::end_frame(::window *window) {
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    // buffer swap is done by pugl
}

gfx::texture *gfx::create_texture(uint8_t *data, int width, int height) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    return (gfx::texture *)(uintptr_t)tex;
}

void gfx::destroy_texture(gfx::texture *texture) {
    if (texture) {
        GLuint tex = (GLuint)(size_t)texture;
        glDeleteTextures(1, &tex);
    }
}

ImTextureID gfx::imgui_texture_id(gfx::texture *texture) {
    return (ImTextureID)(uintptr_t)texture;
}