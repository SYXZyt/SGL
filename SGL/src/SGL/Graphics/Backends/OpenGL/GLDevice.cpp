#include "GLDevice.h"
#include <SGL/Version.h>
#include <SGL/Util/Memory.h>
#include <glad/glad.h>
#include <sstream>
#include <SGL/Util/Logger.h>
#include <SGL/Graphics/VertexArray.h>
#include <SGL/Graphics/Texture2D.h>
#include <SGL/Graphics/Shader.h>
#include <SGL/Graphics/UniformBuffer.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_sdl3.h>
#include <SGL/Graphics/Framebuffer.h>
#include <SGL/Graphics/PostProcess.h>
#include <SGL/Graphics/Backends/OpenGL/GLFramebuffer.h>
#include <SGL/Graphics/Backends/OpenGL/OpenGLThreadSync.h>

template <typename T>
T* GetBackend(void* ptr) {
    return reinterpret_cast<T*>(ptr);
}

#define GetSelf sgl_GLDevice* self = (sgl_GLDevice*)dev

static void GLDevice_SetClearColour(sgl_GraphicsDevice* dev, sgl_Colour colour)
{
    dev->clearColour = colour;
    glClearColor(colour.r, colour.g, colour.b, colour.a);
}

static void GLDevice_SetDepthTestEnabled(sgl_GraphicsDevice* dev, bool enabled)
{
    if (enabled)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
}

static void GLDevice_SetDepthWriteEnabled(sgl_GraphicsDevice* dev, bool enabled) {
    glDepthMask(enabled ? GL_TRUE : GL_FALSE);
}

static void GLDevice_Resize(sgl_GraphicsDevice* dev, sgl_Vec2i newSize)
{
    if (newSize.width <= 0 || newSize.height <= 0)
        return;

    dev->width = newSize.width;
    dev->height = newSize.height;

    glViewport(0, 0, dev->width, dev->height);

    int scale = dev->sceneScale < 1 ? 1 : dev->sceneScale;
    uint32 uscale = (uint32)scale;
    uint32 w = (dev->width + uscale - 1) / uscale;
    uint32 h = (dev->height + uscale - 1) / uscale;
    w += (w & 1);
    h += (h & 1);

    sgl_Framebuffer_Resize(dev->sceneFramebuffer, { (int)w, (int)h });
}

static void GLDevice_SetBlendMode(sgl_GraphicsDevice* dev, sgl_BlendMode mode)
{
    if (mode == sgl_BlendMode_OPAQUE)
    {
        glDisable(GL_BLEND);
        return;
    }

    glEnable(GL_BLEND);

    switch (mode)
    {
        case sgl_BlendMode_ADDITIVE:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_ONE, GL_ONE);
            break;
        case sgl_BlendMode_MULTIPLY:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_DST_COLOR, GL_ZERO);
            break;
        case sgl_BlendMode_MAX:
            glBlendEquation(GL_MAX);
            glBlendFunc(GL_ONE, GL_ONE);
            break;
        case sgl_BlendMode_ALPHA:
        default:
            glBlendEquation(GL_FUNC_ADD);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
    }
}

static void GLDevice_BindBackbuffer(sgl_GraphicsDevice* dev) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void GLDevice_SetFillMode(sgl_GraphicsDevice* dev, sgl_FillMode mode) {
    glPolygonMode(GL_FRONT_AND_BACK, mode == sgl_FillMode_WIRE ? GL_LINE : GL_FILL);
}

static void GLDevice_SetCullMode(sgl_GraphicsDevice* dev, sgl_CullMode mode)
{
    if (mode == sgl_CullMode_NONE)
    {
        glDisable(GL_CULL_FACE);
        return;
    }

    glEnable(GL_CULL_FACE);
    glCullFace(mode == sgl_CullMode_FRONT ? GL_FRONT : GL_BACK);
}

static void GLDevice_BeginFrame(sgl_GraphicsDevice* dev)
{
    sgl_Framebuffer_Bind(dev->sceneFramebuffer);
    sgl_Framebuffer_Clear(dev->sceneFramebuffer, dev->clearColour);

    glDisable(GL_SCISSOR_TEST);

    dev->blendMode = sgl_BlendMode_ALPHA;
    GLDevice_SetBlendMode(dev, sgl_BlendMode_ALPHA);

    // EndFrame disables face culling for the post-process blit, so it must be reasserted here.
    GLDevice_SetCullMode(dev, dev->cullMode);
}

// Leaves blending off and culling/depth testing disabled: GLDevice_EndFrame restores them after the blit
static void GLDevice_ApplyEffects(sgl_GraphicsDevice* dev)
{
    sgl_PostProcess** effects;
    size_t effectCount = sgl_GraphicsDevice_GetEffects(dev, &effects);

    sgl_Framebuffer* currentFramebuffer = dev->sceneFramebuffer;
    sgl_Vec2i sceneSize = sgl_Framebuffer_GetSize(dev->sceneFramebuffer);

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    // Effects replace their target outright (as on DirectX, which binds no blend state here): blending would mix the
    // frame with whatever the never-cleared target held, scaled by the frame's alpha
    dev->blendMode = sgl_BlendMode_OPAQUE;
    GLDevice_SetBlendMode(dev, sgl_BlendMode_OPAQUE);

    // Effects run at the scene's resolution, so the result is scaled up to the window the same way the plain scene is
    glViewport(0, 0, (GLsizei)sceneSize.width, (GLsizei)sceneSize.height);

    for (size_t i = 0; i < effectCount; ++i)
    {
        sgl_PostProcess* effect = effects[i];

        if (!sgl_PostProcess_GetEnabled(effect))
            continue;

        sgl_PostProcess_OnResize(effect);
        sgl_PostProcess_Bind(effect);
        sgl_VertexArray_Bind(dev->screenQuad);
        // Slang ignores register() on GLSL and numbers bindings in declaration order, so this isn't always unit 0
        sgl_Texture_Bind(sgl_Framebuffer_GetTexture(currentFramebuffer), sgl_PostProcess_GetFrameTextureSlot(effect));

        glDrawArrays(GL_TRIANGLES, 0, dev->screenQuad->vertexCount);

        currentFramebuffer = sgl_PostProcess_GetTarget(effect);
    }
}

static void GLDevice_EndFrame(sgl_GraphicsDevice* dev)
{
    sgl_Framebuffer* currentFramebuffer = sgl_GraphicsDevice_GetOutputFramebuffer(dev);

    sgl_Vec2i sourceSize = sgl_Framebuffer_GetSize(currentFramebuffer);
    gluint sourceFbo = ((sgl_GLFramebuffer*)currentFramebuffer)->fbo;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, sourceFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    int destX0 = 0, destY0 = 0, destX1 = dev->width, destY1 = dev->height;

    {
        int scale = dev->sceneScale < 1 ? 1 : dev->sceneScale;
        int scaledWidth = sourceSize.width * scale;
        int scaledHeight = sourceSize.height * scale;

        destX0 = (dev->width - scaledWidth) / 2;
        destY0 = (dev->height - scaledHeight) / 2;
        destX1 = destX0 + scaledWidth;
        destY1 = destY0 + scaledHeight;
    }

    glBlitFramebuffer(
        0, 0,
        sourceSize.width, sourceSize.height,
        destX0, destY0,
        destX1, destY1,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST
    );

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glEnable(GL_CULL_FACE);

    if (dev->depthTestEnabled)
        glEnable(GL_DEPTH_TEST);

    sgl_OpenGLThreadSync_Update();
}

static void GLDevice_SwapBuffer(sgl_GraphicsDevice* dev) {
    sgl_Window_SwapBuffer(dev->window);
}

static void GLDevice_Destroy(sgl_GraphicsDevice* dev)
{
    GetSelf;

    sgl_Framebuffer_Destroy(dev->sceneFramebuffer);

    sgl::Memory::Delete(self);
}

static void GLDevice_DrawInstanced(sgl_GraphicsDevice* dev, sgl_VertexArray* va, sgl_Shader* shr, sgl_Texture** textures, size_t textureCount, sgl_UniformBuffer** buffers, size_t bufferCount, uint32 instanceCount)
{
    sgl_Shader_Bind(shr);
    sgl_VertexArray_Bind(va);

    for (size_t i = 0; i < textureCount; ++i)
        sgl_Texture_Bind(textures[i], (uint32)(bufferCount + i));

    for (size_t i = 0; i < bufferCount; ++i)
        sgl_UniformBuffer_Bind(buffers[i], (uint32)i);

    if (va->indexCount > 0)
        glDrawElementsInstanced(GL_TRIANGLES, va->indexCount, GL_UNSIGNED_INT, nullptr, instanceCount);
    else
        glDrawArraysInstanced(GL_TRIANGLES, 0, va->vertexCount, instanceCount);
}

static void GLDevice_Draw(sgl_GraphicsDevice* dev, sgl_VertexArray* va, sgl_Shader* shr, sgl_Texture** textures, size_t textureCount, sgl_UniformBuffer** buffers, size_t bufferCount)
{
    sgl_Shader_Bind(shr);
    sgl_VertexArray_Bind(va);

    for (size_t i = 0; i < textureCount; ++i)
        sgl_Texture_Bind(textures[i], (uint32)(bufferCount + i));

    for (size_t i = 0; i < bufferCount; ++i)
        sgl_UniformBuffer_Bind(buffers[i], (uint32)i);

    if (va->indexCount > 0)
        glDrawElements(GL_TRIANGLES, va->indexCount, GL_UNSIGNED_INT, nullptr);
    else
        glDrawArrays(GL_TRIANGLES, 0, va->vertexCount);
}

static void GLDevice_SetVsync(sgl_GraphicsDevice* dev, bool enable) {
    SDL_GL_SetSwapInterval(enable ? 1 : 0);
}

static void GLDevice_SetScissor(sgl_GraphicsDevice* dev, bool enabled, sgl_Vec2i position, sgl_Vec2i size)
{
    if (!enabled)
    {
        glDisable(GL_SCISSOR_TEST);
        return;
    }

    glEnable(GL_SCISSOR_TEST);

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);

    GLint flippedY = viewport[1] + viewport[3] - (position.y + size.height);
    glScissor(position.x, flippedY, size.width, size.height);
}

static void GLDevice_ImGui_Init(sgl_GraphicsDevice* dev)
{
    if (!dev->window->cfg.enableImGui)
        return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGui_ImplSDL3_InitForOpenGL(dev->window->window, dev->window->glContext);
    ImGui_ImplOpenGL3_Init("#version 460 core");
}

static void GLDevice_ImGui_Shutdown(sgl_GraphicsDevice* dev)
{
    if (!dev->window->cfg.enableImGui)
            return;

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

static void GLDevice_ImGui_NewFrame(sgl_GraphicsDevice* dev)
{
    if (!dev->window->cfg.enableImGui)
        return;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

static void GLDevice_ImGui_RenderDrawData(sgl_GraphicsDevice* dev)
{
    if (!dev->window->cfg.enableImGui)
            return;

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

static const sgl_GraphicsDeviceVTable gGlVTable =
{
    .SetClearColour = &GLDevice_SetClearColour,
    .SetDepthTestEnabled = &GLDevice_SetDepthTestEnabled,
    .SetDepthWriteEnabled = &GLDevice_SetDepthWriteEnabled,
    .Resize = &GLDevice_Resize,
    .BeginFrame = &GLDevice_BeginFrame,
    .ApplyEffects = &GLDevice_ApplyEffects,
    .EndFrame = &GLDevice_EndFrame,
    .Destroy = &GLDevice_Destroy,
    .SwapBuffer = &GLDevice_SwapBuffer,
    .Draw = &GLDevice_Draw,
    .DrawInstanced = &GLDevice_DrawInstanced,
    .SetVsync = &GLDevice_SetVsync,
    .SetScissor = &GLDevice_SetScissor,
    .BindBackbuffer = &GLDevice_BindBackbuffer,
    .SetBlendMode = &GLDevice_SetBlendMode,
    .SetFillMode = &GLDevice_SetFillMode,
    .SetCullMode = &GLDevice_SetCullMode,

    .ImGui_Init = &GLDevice_ImGui_Init,
    .ImGui_Shutdown = &GLDevice_ImGui_Shutdown,
    .ImGui_NewFrame = &GLDevice_ImGui_NewFrame,
    .ImGui_RenderDrawData = &GLDevice_ImGui_RenderDrawData,
};

sgl_GLDevice* sgl_GLDevice_Create(sgl_Window* window)
{
    sgl_GLDevice* device = sgl::Memory::New<sgl_GLDevice>();
    device->base.clearColour = sgl_Col_CornflowerBlue;
    device->base.window = window;
    device->base.width = window->screenSize.width;
    device->base.height = window->screenSize.height;
    device->base.vtable = &gGlVTable;
    device->base.cullMode = sgl_CullMode_NONE;
    device->base.fillMode = sgl_FillMode_SOLID;

    GLDevice_SetClearColour(&device->base, device->base.clearColour);
    glViewport(0, 0, device->base.width, device->base.height);
    glDisable(GL_CULL_FACE);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    device->base.blendMode = sgl_BlendMode_ALPHA;
    GLDevice_SetBlendMode(&device->base, sgl_BlendMode_ALPHA);

    device->base.sceneScale = 1;
    device->base.sceneFramebuffer = sgl_Framebuffer_Create((sgl_GraphicsDevice*)device, { (int)device->base.width, (int)device->base.height }, true);

    std::stringstream ss;

    ss << "SDL Version: " << SDL_VERSIONNUM_MAJOR(SDL_VERSION) << "." << SDL_VERSIONNUM_MINOR(SDL_VERSION) << "." << SDL_VERSIONNUM_MICRO(SDL_VERSION);
    sgl_Log(ss.str().c_str());
    ss.str("");

    ss << "SGL Version: " << sgl_VersionString();
    sgl_Log(ss.str().c_str());
    ss.str("");

    ss << "OpenGL Version: " << (const char*)glGetString(GL_VERSION);
    sgl_Log(ss.str().c_str());
    ss.str("");

    ss << "GLSL Version: " << (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    sgl_Log(ss.str().c_str());
    ss.str("");

    ss << "Vendor: " << (const char*)glGetString(GL_VENDOR);
    sgl_Log(ss.str().c_str());
    ss.str("");

    ss << "Renderer: " << (const char*)glGetString(GL_RENDERER);
    sgl_Log(ss.str().c_str());

    return device;
}