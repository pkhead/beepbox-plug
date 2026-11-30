#include <cassert>
#include <cstdio>
#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/imgui.h>
#include <pugl/stub.h>

#include "gfx.hpp"
#include "window.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#    define NOMINMAX
#endif
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <windowsx.h>

using namespace plugwin;

struct gfx::window_data {
    IDXGISwapChain1 *swapchain;
    ID3D11RenderTargetView *backbuffer;
};

static ID3D11Device *g_device;
static ID3D11DeviceContext *g_devcon;
static IDXGIFactory2 *g_dxgi_factory;

void gfx::setup_world() {
    D3D_FEATURE_LEVEL feature_level;
    HRESULT s = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL,
                                  0, D3D11_SDK_VERSION, &g_device,
                                  &feature_level, &g_devcon);
    assert(s == S_OK);

    s = CreateDXGIFactory(__uuidof(IDXGIFactory2), (void **)&g_dxgi_factory);
    assert(s == S_OK);
}

void gfx::shutdown_world() {
    g_device->Release();
    g_devcon->Release();
    g_dxgi_factory->Release();
}

void gfx::setup_window(plugwin::window *window) {
    puglSetBackend((PuglView *)window->platform_handle, puglStubBackend());
}

void gfx::realize_window(plugwin::window *window) {
    // initialize swapchain/backbuffer
    PuglView *view = (PuglView *)window->platform_handle;
    gfx::window_data *gfx_data = window->gfx_data = new gfx::window_data{};

    HWND hwnd = (HWND)puglGetNativeView(view);

    DXGI_SWAP_CHAIN_DESC1 scd;
    ZeroMemory(&scd, sizeof(scd));

    scd.BufferCount = 1;
    scd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.SampleDesc.Count = 1;

    HRESULT hr = g_dxgi_factory->CreateSwapChainForHwnd(
        g_device, hwnd, &scd, NULL, NULL, &gfx_data->swapchain);
    assert(hr == S_OK);

    ID3D11Texture2D *back_buffer;
    gfx_data->swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                   (LPVOID *)&back_buffer);
    g_device->CreateRenderTargetView(back_buffer, NULL, &gfx_data->backbuffer);
    back_buffer->Release();

    ImGui_ImplDX11_Init(g_device, g_devcon);
}

void gfx::shutdown_window(plugwin::window *window) {
    ImGui_ImplDX11_Shutdown();

    if (window->gfx_data->swapchain) window->gfx_data->swapchain->Release();
    if (window->gfx_data->backbuffer) window->gfx_data->backbuffer->Release();
}

void gfx::begin_frame(plugwin::window *window) { ImGui_ImplDX11_NewFrame(); }

void gfx::end_frame(plugwin::window *window) {
    const float clear_color[4] = {0.f, 0.f, 0.f, 0.f};
    g_devcon->OMSetRenderTargets(1, &window->gfx_data->backbuffer, nullptr);
    g_devcon->ClearRenderTargetView(window->gfx_data->backbuffer, clear_color);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    window->gfx_data->swapchain->Present(0, 0);
}

gfx::texture *gfx::create_texture(uint8_t *data, int width, int height) {
    // create texture resource
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.ArraySize = 1;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.MipLevels = 1;

    D3D11_SUBRESOURCE_DATA initial_data = {};
    initial_data.pSysMem = data;
    initial_data.SysMemPitch = width * sizeof(uint8_t) * 4;

    ID3D11Texture2D *tex = nullptr;
    HRESULT res = g_device->CreateTexture2D(&desc, &initial_data, &tex);
    if (res != S_OK) {
        fprintf(stderr, "CreateTexture2D failed: %li\n", res);
        return nullptr;
    }

    assert(tex);

    // create the resource view
    ID3D11ShaderResourceView *srv = nullptr;

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = desc.Format;
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Texture2D.MostDetailedMip = 0;
    srv_desc.Texture2D.MipLevels = -1;
    res = g_device->CreateShaderResourceView(tex, &srv_desc, &srv);
    if (res != S_OK) {
        fprintf(stderr, "CreateShaderResourceView failed: %li\n", res);
        return nullptr;
    }

    tex->Release();
    return (gfx::texture *)srv;
}

void gfx::destroy_texture(gfx::texture *texture) {
    if (texture) ((ID3D11ShaderResourceView *)texture)->Release();
}

ImTextureID gfx::imgui_texture_id(gfx::texture *texture) {
    return (ImTextureID)texture;
}