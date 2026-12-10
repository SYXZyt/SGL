#pragma once
#include <SGL/SGL.h>
#include <SGL/Graphics/GraphicsDevice.h>

typedef uint8 sgl_DebugSeverity;
enum
{
    sgl_DebugSeverity_INFO,
    sgl_DebugSeverity_WARNING,
    sgl_DebugSeverity_ERROR,
};

/// @brief Show a message in a graphics debugger (renderdoc, nsight etc)
/// @param gpu The device to use
/// @param severity What severity this message is (INFO, WARNING, ERROR)
/// @param message The string to show
SGL_API extern void sgl_DebugMessage(sgl_GraphicsDevice* gpu, sgl_DebugSeverity severity, const char* message);

/// @brief Group together a series of GPU calls
/// @param gpu The device to use
/// @param name The name of the group
SGL_API extern void sgl_DebugBeginEvent(sgl_GraphicsDevice* gpu, const char* name);

/// @brief Specify the end of an event group
/// @param gpu The device to use
SGL_API extern void sgl_DebugEndEvent(sgl_GraphicsDevice* gpu);