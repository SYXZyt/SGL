#pragma once
#include <SGL/SGL.h>
#include <SGL/Debugging.h>

SGL_API extern void sgl_GLDebugMessage(sgl_DebugSeverity severity, const char* message);

SGL_API extern void sgl_GLDebugBeginEvent(const char* message);
SGL_API extern void sgl_GLDebugEndEvent();