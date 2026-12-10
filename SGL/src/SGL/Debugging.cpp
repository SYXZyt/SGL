#include "Debugging.h"
#include <SGL/Graphics/Backends/DirectX/DXDebugging.h>
#include <SGL/Graphics/Backends/OpenGL/GLDebugging.h>

void sgl_DebugMessage(sgl_GraphicsDevice* gpu, sgl_DebugSeverity severity, const char* message)
{
    if (gpu->window->cfg.backend == sgl_Backend_DIRECTX11)
    {
#ifdef SGL_DIRECTX
        sgl_DXDebugMessage(gpu, severity, message);
#else
        SGL_REPORT_ERROR("DirectX is not supported on this platform");
        return nullptr;
#endif
    }
    else
    {
        sgl_GLDebugMessage(severity, message);
    }
}

void sgl_DebugBeginEvent(sgl_GraphicsDevice* gpu, const char* name)
{
    if (gpu->window->cfg.backend == sgl_Backend_DIRECTX11)
    {
#ifdef SGL_DIRECTX
        sgl_DXDebugBeginEvent(gpu, name);
#else
        SGL_REPORT_ERROR("DirectX is not supported on this platform");
        return nullptr;
#endif
    }
    else
    {
        sgl_GLDebugBeginEvent(name);
    }
}

void sgl_DebugEndEvent(sgl_GraphicsDevice* gpu)
{
    if (gpu->window->cfg.backend == sgl_Backend_DIRECTX11)
    {
#ifdef SGL_DIRECTX
        sgl_DXDebugEndEvent(gpu);
#else
        SGL_REPORT_ERROR("DirectX is not supported on this platform");
        return nullptr;
#endif
    }
    else
    {
        sgl_GLDebugEndEvent();
    }
}