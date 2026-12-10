#ifdef SGL_DIRECTX
#include "DXDebugging.h"
#include <SGL/Graphics/Backends/DirectX/DXDevice.h>
#include <string>

void sgl_DXDebugMessage(sgl_GraphicsDevice* gpu, sgl_DebugSeverity severity, const char* message)
{
    sgl_DXDevice* dx = (sgl_DXDevice*)gpu;
    if (!dx->infoQueue)
        return;

    D3D11_MESSAGE_SEVERITY dxSeverity;
    switch (severity)
    {
        case sgl_DebugSeverity_INFO:
            dxSeverity = D3D11_MESSAGE_SEVERITY_INFO;
            break;

        case sgl_DebugSeverity_WARNING:
            dxSeverity = D3D11_MESSAGE_SEVERITY_WARNING;
            break;

        case sgl_DebugSeverity_ERROR:
        default:
            dxSeverity = D3D11_MESSAGE_SEVERITY_ERROR;
            break;
    }

    dx->infoQueue->AddApplicationMessage(dxSeverity, message);
}

void sgl_DXDebugBeginEvent(sgl_GraphicsDevice* gpu, const char* message)
{
    sgl_DXDevice* dx = (sgl_DXDevice*)gpu;
    if (!dx->annotation)
        return;

    std::wstring name(message, message + strlen(message));
    dx->annotation->BeginEvent(name.c_str());
}

void sgl_DXDebugEndEvent(sgl_GraphicsDevice* gpu)
{
    sgl_DXDevice* dx = (sgl_DXDevice*)gpu;
    if (dx->annotation)
        dx->annotation->EndEvent();
}

#endif