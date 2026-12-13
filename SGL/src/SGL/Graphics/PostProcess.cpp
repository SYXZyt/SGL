#include "PostProcess.h"
#include <SGL/Graphics/Framebuffer.h>
#include <SGL/Graphics/Shader.h>
#include <SGL/Graphics/UniformBuffer.h>
#include <SGL/Util/Memory.h>
#include <cstring>

sgl_PostProcess* sgl_PostProcess_Create(sgl_GraphicsDevice* device, size_t uniformCount)
{
    sgl_PostProcess* pp = sgl::Memory::New<sgl_PostProcess>();
    pp->enabled = true;
    pp->gpu = device;
    pp->shader = sgl_Shader_Create(device, device->screenQuadLayout);
    // Effects run at the scene's resolution, which with pixel-perfect scaling is smaller than the window
    pp->target = sgl_Framebuffer_Create(device, sgl_Framebuffer_GetSize(device->sceneFramebuffer), false);

    // Zeroed, so a slot nothing has been registered in is skipped rather than bound
    pp->uniforms = (sgl_UniformBuffer**)sgl_Malloc(uniformCount * sizeof(sgl_UniformBuffer*));
    if (uniformCount > 0)
        memset(pp->uniforms, 0, uniformCount * sizeof(sgl_UniformBuffer*));
    pp->uniformCount = uniformCount;
    return pp;
}

void sgl_PostProcess_SetUniformCount(sgl_PostProcess* pp, size_t uniformCount)
{
    // At least one slot, so a zero count never reallocates to nothing
    pp->uniforms = (sgl_UniformBuffer**)sgl_Realloc(pp->uniforms, (uniformCount > 0 ? uniformCount : 1) * sizeof(sgl_UniformBuffer*));

    // New slots start empty; ones past the new count are simply dropped (the effect doesn't own the buffers)
    if (uniformCount > pp->uniformCount)
        memset(pp->uniforms + pp->uniformCount, 0, (uniformCount - pp->uniformCount) * sizeof(sgl_UniformBuffer*));

    pp->uniformCount = uniformCount;
}

void sgl_PostProcess_AddUniformBuffer(sgl_PostProcess* pp, sgl_UniformBuffer* buffer, size_t index)
{
    if (index >= pp->uniformCount)
        return;

    pp->uniforms[index] = buffer;
}

sgl_Shader* sgl_PostProcess_GetShader(sgl_PostProcess* pp) {
    return pp->shader;
}

sgl_Framebuffer* sgl_PostProcess_GetTarget(sgl_PostProcess* pp) {
    return pp->target;
}

sgl_Texture* sgl_PostProcess_GetTexture(sgl_PostProcess* pp) {
    return sgl_Framebuffer_GetTexture(pp->target);
}

void sgl_PostProcess_Bind(sgl_PostProcess* pp)
{
    sgl_Framebuffer_Bind(pp->target);
    sgl_Shader_Bind(pp->shader);

    // Slot i is the shader's i-th ConstantBuffer, bound wherever this backend put it. Without reflection (shouldn't happen
    // for a Slang shader) fall back to the slot index
    const sgl_ShaderReflection* reflection = sgl_Shader_GetReflection(pp->shader);

    for (size_t i = 0; i < pp->uniformCount; ++i)
    {
        if (!pp->uniforms[i])
            continue;

        uint32 binding = reflection && i < reflection->bufferCount ? reflection->buffers[i].binding : (uint32)i;
        sgl_UniformBuffer_Bind(pp->uniforms[i], binding);
    }
}

uint32 sgl_PostProcess_GetFrameTextureSlot(sgl_PostProcess* pp)
{
    const sgl_ShaderReflection* reflection = sgl_Shader_GetReflection(pp->shader);
    return reflection && reflection->textureCount > 0 ? reflection->textures[0].binding : 0;
}

void sgl_PostProcess_OnResize(sgl_PostProcess* pp)
{
    sgl_Vec2i sceneSize = sgl_Framebuffer_GetSize(pp->gpu->sceneFramebuffer);
    sgl_Vec2i targetSize = sgl_Framebuffer_GetSize(pp->target);

    if (sceneSize.width != targetSize.width || sceneSize.height != targetSize.height)
        sgl_Framebuffer_Resize(pp->target, sceneSize);
}

void sgl_PostProcess_Destroy(sgl_PostProcess* pp)
{
    sgl_Free(pp->uniforms);
    sgl_Framebuffer_Destroy(pp->target);
    sgl_Shader_Destroy(pp->shader);
    sgl::Memory::Delete(pp);
}

void sgl_PostProcess_SetEnabled(sgl_PostProcess* pp, bool enabled) {
    pp->enabled = enabled;
}

bool sgl_PostProcess_GetEnabled(sgl_PostProcess* pp) {
    return pp->enabled;
}