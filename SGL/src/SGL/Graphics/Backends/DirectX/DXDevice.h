#pragma once
#ifdef SGL_DIRECTX
#include <SGL/Graphics/GraphicsDevice.h>
#include <d3d11.h>
#include <d3d11_1.h>

SGL_BEGIN

/// @brief DirectX graphics device
typedef struct sgl_DXDevice sgl_sealed
{
    sgl_GraphicsDevice base;

    ID3D11Device* device;
    ID3D11DeviceContext* ctx;
    IDXGISwapChain* swapchain;

    ID3D11DepthStencilState* depthStencilState;
    ID3D11DepthStencilState* depthStencilDisabledState;
    ID3D11DepthStencilState* depthStencilReadOnlyState;

    ID3D11RasterizerState* rasterStates[2][sgl_CullMode_COUNT]; // indexed by [sgl_FillMode][sgl_CullMode]
    ID3D11RasterizerState* postProState;

    ID3D11BlendState* spriteBlendState;
    ID3D11BlendState* blendStates[sgl_BlendMode_COUNT];

    ID3D11InfoQueue* infoQueue;
    ID3DUserDefinedAnnotation* annotation;

    sgl_Shader* blitShader;

    ID3D11RenderTargetView* backBufferRtv;

    size_t boundTextureCount;
} sgl_DXDevice;

/// @brief Create a new DirectX device
SGL_API extern sgl_DXDevice* sgl_DXDevice_Create(sgl_Window* window, sgl_VertexLayout* screenQuadLayout);

SGL_END

#endif