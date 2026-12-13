#pragma once
#include <SGL/SGL.h>
#include <SGL/Util/String.h>

SGL_BEGIN

struct sgl_VertexLayout;
struct sgl_GraphicsDevice;
struct sgl_Shader;

/// @brief The scalar type making up a reflected shader value
typedef enum sgl_ShaderScalarType
{
    sgl_ShaderScalarType_UNKNOWN,
    sgl_ShaderScalarType_FLOAT,
    sgl_ShaderScalarType_INT,
    sgl_ShaderScalarType_UINT,
    sgl_ShaderScalarType_BOOL,
} sgl_ShaderScalarType;

/// @brief A user attribute on a reflected field, e.g. [Range(0, 1)]. Declare it in the shader source with
/// [__AttributeUsage(_AttributeTargets.Var)] struct RangeAttribute { float min; float max; }; and it's reflected as "Range"
typedef struct sgl_ShaderAttribute sgl_sealed
{
    char name[32];
    /// @brief Numeric arguments, in order. Int arguments are converted; string arguments are skipped
    float args[4];
    uint32 argCount;
} sgl_ShaderAttribute;

/// @brief One value inside a constant buffer. Nested structs are flattened, named "outer.inner"
typedef struct sgl_ShaderField sgl_sealed
{
    char name[64];
    sgl_ShaderScalarType scalarType;
    /// @brief 1x1 for a scalar, 1xN for a vector, RxC for a matrix
    uint32 rows;
    uint32 columns;
    /// @brief 0 when the field isn't an array
    uint32 arrayCount;
    /// @brief Byte distance between array elements, or 0 when the field isn't an array
    uint32 arrayStride;
    /// @brief Byte offset in the buffer, using the packing rules of the backend the shader was compiled for
    uint32 offset;
    uint32 size;
    sgl_ShaderAttribute* attributes;
    uint32 attributeCount;
} sgl_ShaderField;

/// @brief A ConstantBuffer the shader declares
typedef struct sgl_ShaderBufferInfo sgl_sealed
{
    char name[64];
    /// @brief The slot to bind it at: its register(bN) on DirectX, or the binding Slang assigned on OpenGL
    uint32 binding;
    /// @brief Size in bytes, rounded up to 16 as DirectX requires
    uint32 size;
    sgl_ShaderField* fields;
    uint32 fieldCount;
} sgl_ShaderBufferInfo;

/// @brief A texture (Sampler2D etc.) the shader declares
typedef struct sgl_ShaderTextureInfo sgl_sealed
{
    char name[64];
    /// @brief The slot to bind it at: its register(tN) on DirectX, or the texture unit Slang assigned on OpenGL
    uint32 binding;
} sgl_ShaderTextureInfo;

/// @brief What a Slang shader declares, in declaration order. Only shaders loaded through Slang have one
typedef struct sgl_ShaderReflection sgl_sealed
{
    sgl_ShaderBufferInfo* buffers;
    uint32 bufferCount;
    sgl_ShaderTextureInfo* textures;
    uint32 textureCount;
} sgl_ShaderReflection;
typedef struct sgl_ShaderVTable sgl_sealed
{
    void (*Bind)(struct sgl_Shader* self);
    void (*Destroy)(struct sgl_Shader* self);
} sgl_ShaderVTable;

/// @brief A shader
typedef struct sgl_Shader sgl_sealed
{
    const sgl_ShaderVTable* vtable;
    sgl_String data_vcode;
    sgl_String data_fcode;
    struct sgl_GraphicsDevice* gpu;
    struct sgl_VertexLayout* layout;

    /// @brief Checks if the data has been created on the GPU. Bind (which must run on main thread) will upload data
    bool gpuLoaded;

    char vertexEntryName[64];
    char fragmentEntryName[64];

    /// @brief Set by sgl_Shader_Load_Slang_Source, NULL otherwise. Owned by the shader
    sgl_ShaderReflection* reflection;
} sgl_Shader;

/// @brief Create a new shader
/// @param gpu The device to use
/// @param layout The vertex layout
/// @return A new blank shader
SGL_API extern sgl_Shader* sgl_Shader_Create(struct sgl_GraphicsDevice* gpu, struct sgl_VertexLayout* layout);

/// @brief Load a shader by source using the API specific language (GLSL/HLSL)
/// @param shader The shader to load into
/// @param vSrc Vertex shader source
/// @param fSrc Fragment shader source
SGL_API extern void sgl_Shader_Load_Source(sgl_Shader* shader, const char* vSrc, const char* fSrc);

/// @brief Load a shader from two files. Expected to be the API specific languge (GLSL/HLSL)
/// @param shader The shader to load into
/// @param vFile The name of the vertex file
/// @param fFile The name of the fragment file
SGL_API extern void sgl_Shader_Load_File(sgl_Shader* shader, const char* vFile, const char* fFile);

/// @brief Load a shader from a file using Slang
/// @param shader The shader to load into
/// @param file The name of the .slang file
/// @param vertexEntry The name of the vertex entry point
/// @param fragmentEntry The name of the fragment entry point
SGL_API extern void sgl_Shader_Load_Slang_File(sgl_Shader* shader, const char* file, const char* vertexEntry, const char* fragmentEntry);

/// @brief Load a shader from source using Slang
/// @param shader The shader to load into
/// @param slangSource The shader source code
/// @param vertexEntry The name of the vertex entry point
/// @param fragmentEntry The name of the fragment entry point
/// @return False if the source couldn't be compiled, in which case the errors have been reported
SGL_API extern bool sgl_Shader_Load_Slang_Source(sgl_Shader* shader, const char* slangSource, const char* vertexEntry, const char* fragmentEntry);

/// @brief What the shader declares: its constant buffers (with their fields' layout) and textures, with the slot each binds
/// at on this backend. Valid once sgl_Shader_Load_Slang_Source has succeeded
/// @param shader The shader to inspect
/// @return The reflection, or NULL if the shader wasn't loaded through Slang. Owned by the shader
SGL_API extern const sgl_ShaderReflection* sgl_Shader_GetReflection(sgl_Shader* shader);

/// @brief Find a constant buffer by name
/// @return Its index in reflection->buffers, or -1 if there's none by that name
SGL_API extern int32 sgl_ShaderReflection_FindBuffer(const sgl_ShaderReflection* reflection, const char* name);

/// @brief Find a field in any of the constant buffers, by name ("outer.inner" for a nested struct's field)
/// @param outBufferIndex Set to the index of the buffer holding it, if found. May be NULL
/// @return The field, or NULL if there's none by that name
SGL_API extern const sgl_ShaderField* sgl_ShaderReflection_FindField(const sgl_ShaderReflection* reflection, const char* name, uint32* outBufferIndex);

/// @brief Find a field's attribute by name ("Range" for [Range(...)])
/// @return The attribute, or NULL if the field doesn't have it
SGL_API extern const sgl_ShaderAttribute* sgl_ShaderField_FindAttribute(const sgl_ShaderField* field, const char* name);

/// @brief Find a texture by name
/// @return Its index in reflection->textures, or -1 if there's none by that name
SGL_API extern int32 sgl_ShaderReflection_FindTexture(const sgl_ShaderReflection* reflection, const char* name);

/// @brief Destroy a shader
/// @param shader The shader to destroy
SGL_API extern void sgl_Shader_Destroy(sgl_Shader* shader);

/// @brief Bind a shader for use
/// @param shader The shader to bind
SGL_API extern void sgl_Shader_Bind(sgl_Shader* shader);

SGL_END