#pragma once
#include <SGL/SGL.h>
#include <SGL/Debugging.h>
#include <SGL/Graphics/GraphicsDevice.h>

#ifdef SGL_DIRECTX

SGL_API extern void sgl_DXDebugMessage(sgl_GraphicsDevice* gpu, sgl_DebugSeverity severity, const char* message);

SGL_API extern void sgl_DXDebugBeginEvent(sgl_GraphicsDevice* gpu, const char* message);
SGL_API extern void sgl_DXDebugEndEvent(sgl_GraphicsDevice* gpu);

#endif