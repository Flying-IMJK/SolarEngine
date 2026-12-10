#pragma once

#include "Runtime/API.h"
#include "Runtime/Core/Types/Strings/String.h"
#include "Runtime/ShaderCompilation/ShaderCompileTypes.h"
#include "Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifact.h"

namespace slang
{
    struct IGlobalSession;
    struct ISession;
    struct IComponentType;
    struct ShaderReflection;
    typedef struct ShaderReflection ProgramLayout;
}

namespace Slang
{
    template<typename T>
    class ComPtr;
}

namespace SE
{
    class SlangShaderFileSystem;

    class SE_API_RUNTIME SlangShaderCompiler
	{
	public:
		ShaderCompileResult Compile(const ShaderCompileRequest& request);

	private:

        bool CreateSession(slang::IGlobalSession* globalSession,
                SlangShaderFileSystem&            fileSystem,
                const ShaderProfile               profile,
                const ShaderVariantPlan&          variant,
                Slang::ComPtr<slang::ISession>&   session,
                String&                           error);

        List<String>& GetRootFilesPath();

        bool BuildReflection(slang::IComponentType*   linked,
                             const List<ShaderStage>& stages,
                             int                      targetIndex,
                             slang::ProgramLayout*    layout,
                             ShaderReflectionIR&      output,
                             String&                  error);

		void AddDiagnostic(const String& text);
		void AddSlangDiagnostics(void* diagnosticsBlob);

		String m_Diagnostics;

	};
}
