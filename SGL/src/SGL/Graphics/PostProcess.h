#pragma once
#include <SGL/SGL.h>
#include <SGL/Graphics/Shader.h>
#include <SGL/Graphics/GraphicsDevice.h>

SGL_BEGIN

struct sgl_UniformBuffer;
struct sgl_Framebuffer;
struct sgl_Texture;

/// @brief A post processing effect
typedef struct sgl_PostProcess sgl_sealed
{
    sgl_GraphicsDevice* gpu;
    sgl_Shader* shader;
    struct sgl_Framebuffer* target;
    bool enabled;
    struct sgl_UniformBuffer** uniforms;
    size_t uniformCount;
} sgl_PostProcess;

/// @brief Create a new post processing effect
/// @param device The device to use
/// @param uniformCount How many uniforms this effects expects
SGL_API extern sgl_PostProcess* sgl_PostProcess_Create(sgl_GraphicsDevice* device, size_t uniformCount);

/// @brief Change how many uniform buffer slots the effect has, e.g. once its shader is compiled and its reflection says
/// how many ConstantBuffers it declares. Existing slots below the new count are kept
/// @param pp The effect to resize
/// @param uniformCount The new slot count
SGL_API extern void sgl_PostProcess_SetUniformCount(sgl_PostProcess* pp, size_t uniformCount);

/// @brief Register a uniform buffer for a post processing effect. The effect doesn't own it: it must outlive the effect,
/// or be unregistered by passing NULL. Slots left empty aren't bound
/// @param pp The effect to register with
/// @param buffer The uniform buffer to register, or NULL to clear the slot
/// @param index Which of the shader's ConstantBuffers it fills, counted in declaration order; it's bound at the slot the
/// shader's reflection gives that buffer. Must be less than the effect's uniform count
SGL_API extern void sgl_PostProcess_AddUniformBuffer(sgl_PostProcess* pp, struct sgl_UniformBuffer* buffer, size_t index);

/// @brief Get the shader that an effect uses
/// @param pp The effect to get the shader of
SGL_API extern sgl_Shader* sgl_PostProcess_GetShader(sgl_PostProcess* pp);

/// @brief The offscreen render target this effect draws into
/// @param pp The effect to use
SGL_API extern struct sgl_Framebuffer* sgl_PostProcess_GetTarget(sgl_PostProcess* pp);

/// @brief The texture produced by the effect
/// @param pp The effect to use
SGL_API extern struct sgl_Texture* sgl_PostProcess_GetTexture(sgl_PostProcess* pp);

/// @brief Bind a post processing effect
/// @param pp The effect to bind
SGL_API extern void sgl_PostProcess_Bind(sgl_PostProcess* pp);

/// @brief The slot to bind the incoming frame at: the binding of the first texture the shader declares
/// @param pp The effect to use
SGL_API extern uint32 sgl_PostProcess_GetFrameTextureSlot(sgl_PostProcess* pp);

/// @brief Resize the internal target of a post processing effect to match the device's scene target, if it doesn't already
/// (DO NOT CALL. The graphics device will automatically call this)
/// @param pp
SGL_API extern void sgl_PostProcess_OnResize(sgl_PostProcess* pp);

/// @brief Destroy a post processing effect. The device doesn't own its effects: remove it from the device first
/// (sgl_GraphicsDevice_RemoveEffect) if it was added
/// @param pp The effect to destroy
SGL_API extern void sgl_PostProcess_Destroy(sgl_PostProcess* pp);

/// @brief Set whether a post processing effect should be used or not
/// @param pp The effect to dis/enable
/// @param enabled true to enable the effect, false to disable
SGL_API extern void sgl_PostProcess_SetEnabled(sgl_PostProcess* pp, bool enabled);

/// @brief Check if a post processing effect is active or not
/// @param pp The effect to check
/// @return True if the effect is active, or false otherwise
SGL_API extern bool sgl_PostProcess_GetEnabled(sgl_PostProcess* pp);

SGL_END