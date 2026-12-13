#include "Shader.h"
#include <SGL/Util/Error.h>
#include <SGL/Graphics/Backends/OpenGL/GLShader.h>
#include <SGL/Graphics/Backends/DirectX/DXShader.h>
#include <SGL/Graphics/GraphicsDevice.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstring>
#include <SGL/Graphics/VertexLayout.h>
#include <SGL/Util/Logger.h>
#include <SGL/Util/Memory.h>
#include <slang.h>
#include <slang-com-ptr.h>
#include <vector>

static void LogSlangDiagnostics(slang::IBlob* diagnostics)
{
	if (diagnostics && diagnostics->getBufferSize() > 0)
		sgl_LogWarning((std::string("Slang: ") + (const char*)diagnostics->getBufferPointer()).c_str());
}

static slang::IGlobalSession* GetSlangGlobalSession()
{
	static Slang::ComPtr<slang::IGlobalSession> session;
	if (!session)
		slang::createGlobalSession(session.writeRef());

	return session.get();
}

struct FieldBuild final
{
	sgl_ShaderField field;
	std::vector<sgl_ShaderAttribute> attributes;
};

struct BufferBuild final
{
	sgl_ShaderBufferInfo info;
	std::vector<FieldBuild> fields;
};

template <size_t N>
static void CopyName(char(&dest)[N], const char* src)
{
	dest[0] = '\0';
	if (src)
		strncat(dest, src, N - 1);
}

static sgl_ShaderScalarType ToScalarType(slang::TypeReflection::ScalarType type)
{
	switch (type)
	{
	case slang::TypeReflection::Float16:
	case slang::TypeReflection::Float32:
	case slang::TypeReflection::Float64:
		return sgl_ShaderScalarType_FLOAT;
	case slang::TypeReflection::Int8:
	case slang::TypeReflection::Int16:
	case slang::TypeReflection::Int32:
	case slang::TypeReflection::Int64:
		return sgl_ShaderScalarType_INT;
	case slang::TypeReflection::UInt8:
	case slang::TypeReflection::UInt16:
	case slang::TypeReflection::UInt32:
	case slang::TypeReflection::UInt64:
		return sgl_ShaderScalarType_UINT;
	case slang::TypeReflection::Bool:
		return sgl_ShaderScalarType_BOOL;
	default:
		return sgl_ShaderScalarType_UNKNOWN;
	}
}

static std::vector<sgl_ShaderAttribute> ReadAttributes(slang::VariableReflection* variable)
{
	std::vector<sgl_ShaderAttribute> attributes;
	if (!variable)
		return attributes;

	for (unsigned i = 0; i < variable->getUserAttributeCount(); ++i)
	{
		slang::Attribute* attribute = variable->getUserAttributeByIndex(i);

		sgl_ShaderAttribute out = {};
		CopyName(out.name, attribute->getName());

		uint32 argCount = attribute->getArgumentCount();
		for (uint32 a = 0; a < argCount && out.argCount < 4; ++a)
		{
			float f = 0.0f;
			int n = 0;

			if (SLANG_SUCCEEDED(attribute->getArgumentValueFloat(a, &f)))
				out.args[out.argCount++] = f;
			else if (SLANG_SUCCEEDED(attribute->getArgumentValueInt(a, &n)))
				out.args[out.argCount++] = (float)n;
		}

		attributes.push_back(out);
	}

	return attributes;
}


static void ReadStructFields(slang::TypeLayoutReflection* structLayout, size_t baseOffset, const std::string& prefix, std::vector<FieldBuild>& out)
{
	for (unsigned i = 0; i < structLayout->getFieldCount(); ++i)
	{
		slang::VariableLayoutReflection* fieldLayout = structLayout->getFieldByIndex(i);
		slang::TypeLayoutReflection* type = fieldLayout->getTypeLayout();

		std::string name = prefix + (fieldLayout->getName() ? fieldLayout->getName() : "");
		size_t offset = baseOffset + fieldLayout->getOffset(slang::ParameterCategory::Uniform);

		uint32 arrayCount = 0, arrayStride = 0;
		if (type->getKind() == slang::TypeReflection::Kind::Array)
		{
			arrayCount = (uint32)type->getElementCount();
			arrayStride = (uint32)type->getElementStride(SLANG_PARAMETER_CATEGORY_UNIFORM);
			type = type->getElementTypeLayout();
		}

		slang::TypeReflection::Kind kind = type->getKind();

		if (kind == slang::TypeReflection::Kind::Struct && arrayCount == 0)
		{
			ReadStructFields(type, offset, name + ".", out);
			continue;
		}

		if (kind != slang::TypeReflection::Kind::Scalar && kind != slang::TypeReflection::Kind::Vector && kind != slang::TypeReflection::Kind::Matrix)
			continue;

		FieldBuild build = {};
		CopyName(build.field.name, name.c_str());
		build.field.scalarType = ToScalarType(type->getScalarType());
		build.field.rows = kind == slang::TypeReflection::Kind::Matrix ? type->getRowCount() : 1;
		build.field.columns = kind == slang::TypeReflection::Kind::Matrix ? type->getColumnCount()
			: kind == slang::TypeReflection::Kind::Vector ? (uint32)type->getElementCount() : 1;
		build.field.arrayCount = arrayCount;
		build.field.arrayStride = arrayStride;
		build.field.offset = (uint32)offset;
		build.field.size = (uint32)fieldLayout->getTypeLayout()->getSize(slang::ParameterCategory::Uniform);
		build.attributes = ReadAttributes(fieldLayout->getVariable());

		out.push_back(std::move(build));
	}
}

template <typename T>
static T* CopyArray(const std::vector<T>& items)
{
	if (items.empty())
		return nullptr;

	T* array = (T*)sgl_Malloc(items.size() * sizeof(T));
	memcpy(array, items.data(), items.size() * sizeof(T));
	return array;
}

static sgl_ShaderReflection* BuildReflection(slang::ProgramLayout* layout)
{
	std::vector<BufferBuild> buffers;
	std::vector<sgl_ShaderTextureInfo> textures;

	for (unsigned i = 0; i < layout->getParameterCount(); ++i)
	{
		slang::VariableLayoutReflection* param = layout->getParameterByIndex(i);
		slang::TypeLayoutReflection* type = param->getTypeLayout();

		switch (type->getKind())
		{
		case slang::TypeReflection::Kind::ConstantBuffer:
		{
			slang::TypeLayoutReflection* element = type->getElementTypeLayout();

			BufferBuild build = {};
			CopyName(build.info.name, param->getName());
			build.info.binding = param->getBindingIndex();

			size_t size = element->getSize(slang::ParameterCategory::Uniform);
			build.info.size = (uint32)((size + 15) & ~(size_t)15);

			if (element->getKind() == slang::TypeReflection::Kind::Struct)
				ReadStructFields(element, 0, "", build.fields);

			buffers.push_back(std::move(build));
			break;
		}
		case slang::TypeReflection::Kind::Resource:
		{
			sgl_ShaderTextureInfo info = {};
			CopyName(info.name, param->getName());
			info.binding = param->getBindingIndex();
			textures.push_back(info);
			break;
		}
		default:
			break;
		}
	}

	sgl_ShaderReflection* reflection = (sgl_ShaderReflection*)sgl_Malloc(sizeof(sgl_ShaderReflection));
	memset(reflection, 0, sizeof(sgl_ShaderReflection));

	std::vector<sgl_ShaderBufferInfo> bufferInfos;
	for (BufferBuild& build : buffers)
	{
		std::vector<sgl_ShaderField> fields;
		for (FieldBuild& field : build.fields)
		{
			field.field.attributes = CopyArray(field.attributes);
			field.field.attributeCount = (uint32)field.attributes.size();
			fields.push_back(field.field);
		}

		build.info.fields = CopyArray(fields);
		build.info.fieldCount = (uint32)fields.size();
		bufferInfos.push_back(build.info);
	}

	reflection->buffers = CopyArray(bufferInfos);
	reflection->bufferCount = (uint32)bufferInfos.size();
	reflection->textures = CopyArray(textures);
	reflection->textureCount = (uint32)textures.size();
	return reflection;
}

static void DestroyReflection(sgl_ShaderReflection* reflection)
{
	if (!reflection)
		return;

	for (uint32 b = 0; b < reflection->bufferCount; ++b)
	{
		sgl_ShaderBufferInfo& buffer = reflection->buffers[b];
		for (uint32 f = 0; f < buffer.fieldCount; ++f)
			sgl_Free(buffer.fields[f].attributes);

		sgl_Free(buffer.fields);
	}

	sgl_Free(reflection->buffers);
	sgl_Free(reflection->textures);
	sgl_Free(reflection);
}

const sgl_ShaderReflection* sgl_Shader_GetReflection(sgl_Shader* shader) {
	return shader->reflection;
}

int32 sgl_ShaderReflection_FindBuffer(const sgl_ShaderReflection* reflection, const char* name)
{
	if (!reflection)
		return -1;

	for (uint32 i = 0; i < reflection->bufferCount; ++i)
		if (strcmp(reflection->buffers[i].name, name) == 0)
			return (int32)i;

	return -1;
}

const sgl_ShaderField* sgl_ShaderReflection_FindField(const sgl_ShaderReflection* reflection, const char* name, uint32* outBufferIndex)
{
	if (!reflection)
		return nullptr;

	for (uint32 b = 0; b < reflection->bufferCount; ++b)
	{
		const sgl_ShaderBufferInfo& buffer = reflection->buffers[b];

		for (uint32 f = 0; f < buffer.fieldCount; ++f)
		{
			if (strcmp(buffer.fields[f].name, name) != 0)
				continue;

			if (outBufferIndex)
				*outBufferIndex = b;

			return &buffer.fields[f];
		}
	}

	return nullptr;
}

const sgl_ShaderAttribute* sgl_ShaderField_FindAttribute(const sgl_ShaderField* field, const char* name)
{
	for (uint32 i = 0; i < field->attributeCount; ++i)
		if (strcmp(field->attributes[i].name, name) == 0)
			return &field->attributes[i];

	return nullptr;
}

int32 sgl_ShaderReflection_FindTexture(const sgl_ShaderReflection* reflection, const char* name)
{
	if (!reflection)
		return -1;

	for (uint32 i = 0; i < reflection->textureCount; ++i)
		if (strcmp(reflection->textures[i].name, name) == 0)
			return (int32)i;

	return -1;
}

void sgl_Shader_Load_Source(sgl_Shader* shader, const char* vSrc, const char* fSrc)
{
	if (shader->data_fcode.len || shader->data_vcode.len)
		SGL_REPORT_ERROR("Shader already has already had contents assigned");

	shader->data_vcode = sgl_MakeString(vSrc);
	shader->data_fcode = sgl_MakeString(fSrc);
}

void sgl_Shader_Load_Slang_File(sgl_Shader* shader, const char* file, const char* vertexEntry, const char* fragmentEntry)
{
	if (!std::filesystem::exists(file))
	{
		SGL_REPORT_ERROR(std::format("Could not find file: {}", file).c_str());
		return;
	}

	std::ifstream in(file);

	std::stringstream iss;
	iss << in.rdbuf();

	sgl_Shader_Load_Slang_Source(shader, iss.str().c_str(), vertexEntry, fragmentEntry);
}

bool sgl_Shader_Load_Slang_Source(sgl_Shader* shader, const char* slangSource, const char* vertexEntry, const char* fragmentEntry)
{
	bool isDX = shader->gpu->window->cfg.backend == sgl_Backend_DIRECTX11;

	slang::IGlobalSession* globalSession = GetSlangGlobalSession();
	if (!globalSession)
	{
		SGL_REPORT_ERROR("Failed to create Slang global session");
		return false;
	}

	slang::TargetDesc target = {};
	target.format = isDX ? SLANG_HLSL : SLANG_GLSL;
	target.profile = globalSession->findProfile(isDX ? "sm_5_0" : "glsl_440");

	slang::SessionDesc sessionDesc = {};
	sessionDesc.targets = &target;
	sessionDesc.targetCount = 1;
	sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;

	Slang::ComPtr<slang::ISession> session;
	if (SLANG_FAILED(globalSession->createSession(sessionDesc, session.writeRef())))
	{
		SGL_REPORT_ERROR("Failed to create Slang session");
		return false;
	}

	Slang::ComPtr<slang::IBlob> loadDiagnostics;
	slang::IModule* module = session->loadModuleFromSourceString("sgl_shader", "sgl_shader.slang", slangSource, loadDiagnostics.writeRef());
	LogSlangDiagnostics(loadDiagnostics);

	if (!module)
	{
		SGL_REPORT_ERROR("Slang failed to load shader module");
		return false;
	}

	Slang::ComPtr<slang::IEntryPoint> vsEntry, fsEntry;
	module->findEntryPointByName(vertexEntry, vsEntry.writeRef());
	module->findEntryPointByName(fragmentEntry, fsEntry.writeRef());

	if (!vsEntry || !fsEntry)
	{
		SGL_REPORT_ERROR((std::string("Slang: could not find entry point(s) '") + vertexEntry + "'/'" + fragmentEntry + "'").c_str());
		return false;
	}

	slang::IComponentType* components[] = { module, vsEntry.get(), fsEntry.get() };

	Slang::ComPtr<slang::IComponentType> program;
	Slang::ComPtr<slang::IBlob> compositeDiagnostics;
	session->createCompositeComponentType(components, 3, program.writeRef(), compositeDiagnostics.writeRef());
	LogSlangDiagnostics(compositeDiagnostics);

	Slang::ComPtr<slang::IComponentType> linkedProgram;
	Slang::ComPtr<slang::IBlob> linkDiagnostics;
	program->link(linkedProgram.writeRef(), linkDiagnostics.writeRef());
	LogSlangDiagnostics(linkDiagnostics);

	if (!linkedProgram)
	{
		SGL_REPORT_ERROR("Slang failed to link shader program");
		return false;
	}

	Slang::ComPtr<slang::IBlob> vsCode, fsCode, vsCodeDiag, fsCodeDiag;
	linkedProgram->getEntryPointCode(0, 0, vsCode.writeRef(), vsCodeDiag.writeRef());
	linkedProgram->getEntryPointCode(1, 0, fsCode.writeRef(), fsCodeDiag.writeRef());
	LogSlangDiagnostics(vsCodeDiag);
	LogSlangDiagnostics(fsCodeDiag);

	if (!vsCode || !fsCode)
	{
		SGL_REPORT_ERROR("Slang failed to generate target code");
		return false;
	}

	if (isDX)
	{
		strncpy(shader->vertexEntryName, vertexEntry, sizeof(shader->vertexEntryName) - 1);
		strncpy(shader->fragmentEntryName, fragmentEntry, sizeof(shader->fragmentEntryName) - 1);
	}

	// Taken from the same target the code was generated for, so offsets and bindings follow this backend's rules
	Slang::ComPtr<slang::IBlob> layoutDiagnostics;
	slang::ProgramLayout* programLayout = linkedProgram->getLayout(0, layoutDiagnostics.writeRef());
	LogSlangDiagnostics(layoutDiagnostics);

	DestroyReflection(shader->reflection);
	shader->reflection = programLayout ? BuildReflection(programLayout) : nullptr;

	std::string vsSource((const char*)vsCode->getBufferPointer(), vsCode->getBufferSize());
	std::string fsSource((const char*)fsCode->getBufferPointer(), fsCode->getBufferSize());

	sgl_Shader_Load_Source(shader, vsSource.c_str(), fsSource.c_str());
	return true;
}

void sgl_Shader_Load_File(sgl_Shader* shader, const char* vFile, const char* fFile)
{
	if (!std::filesystem::exists(vFile))
	{
		SGL_REPORT_ERROR((std::string("Could not find file: ") + vFile).c_str());
		return;
	}

	if (!std::filesystem::exists(fFile))
	{
		SGL_REPORT_ERROR((std::string("Could not find file: ") + fFile).c_str());
		return;
	}

	std::ifstream v(vFile);
	std::ifstream f(fFile);

	std::stringstream vs, fs;
	vs << v.rdbuf();
	fs << f.rdbuf();

	sgl_Shader_Load_Source(shader, vs.str().c_str(), fs.str().c_str());
}

sgl_Shader* sgl_Shader_Create(sgl_GraphicsDevice* gpu, sgl_VertexLayout* layout)
{
	sgl_Shader* shader = nullptr;
	sgl_VertexLayout* ourLayout = sgl_VertexLayout_DeepCopy(layout);

	if (gpu->window->cfg.backend == sgl_Backend_OPENGL)
	{
		shader = (sgl_Shader*)sgl_GLShader_Create();
	}
	else if (gpu->window->cfg.backend == sgl_Backend_DIRECTX11)
	{
#ifdef SGL_DIRECTX
		shader = (sgl_Shader*)sgl_DXShader_Create();
#else
		SGL_REPORT_ERROR("DirectX is not supported on this platform");
		return nullptr;
#endif
	}
	else
	{
		SGL_REPORT_ERROR("Unsupported backend");
		return nullptr;
	}

	shader->gpu = gpu;
	shader->layout = ourLayout;
	shader->reflection = nullptr;

	strcpy(shader->vertexEntryName, "main");
	strcpy(shader->fragmentEntryName, "main");

	return shader;
}

void sgl_Shader_Destroy(sgl_Shader* shader)
{
	if (!shader->gpuLoaded)
	{
		sgl_FreeString(shader->data_vcode);
		sgl_FreeString(shader->data_fcode);
	}

	DestroyReflection(shader->reflection);
	shader->reflection = nullptr;

	sgl_VertexLayout_Destroy(shader->layout);
	shader->vtable->Destroy(shader);
}

void sgl_Shader_Bind(sgl_Shader* shader) {
	shader->vtable->Bind(shader);
}