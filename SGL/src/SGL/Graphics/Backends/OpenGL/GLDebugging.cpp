#include "GLDebugging.h"
#include <glad/glad.h>

void sgl_GLDebugMessage(sgl_DebugSeverity severity, const char* message)
{
    GLenum glSeverity;
    switch (severity)
    {
        case sgl_DebugSeverity_INFO:
            glSeverity = GL_DEBUG_SEVERITY_LOW;
            break;

        case sgl_DebugSeverity_WARNING:
            glSeverity = GL_DEBUG_SEVERITY_MEDIUM;
            break;

        case sgl_DebugSeverity_ERROR:
        default:
            glSeverity = GL_DEBUG_SEVERITY_HIGH;
            break;
    }

    glDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_MARKER, 0, glSeverity, -1, message);
}

void sgl_GLDebugBeginEvent(const char* message) {
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, message);
}

void sgl_GLDebugEndEvent() {
    glPopDebugGroup();
}