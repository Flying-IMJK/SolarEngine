[__AttributeUsage(_AttributeTargets.Struct)]
struct ShaderProgramAttribute {};

[__AttributeUsage(_AttributeTargets.Struct)]
struct ShaderStageAttribute
{
	string stage;
	string entry;
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct ShaderMacroGroupAttribute
{
	string name;
	string members;
};


enum ShadeTarget
{

	/// <summary>
	/// The features set defined by the core capabilities of OpenGL ES2.
	/// </summary>
	ES2 = 0,

	/// <summary>
	/// The features set defined by the core capabilities of OpenGL ES3.
	/// </summary>
	ES3 = 1,

	/// <summary>
	/// The features set defined by the core capabilities of OpenGL ES3.1.
	/// </summary>
	ES3_1 = 2,

	/// <summary>
	/// The features set defined by the core capabilities of DirectX 10 Shader Model 4.
	/// </summary>
	SM4 = 3,

	/// <summary>
	/// The features set defined by the core capabilities of DirectX 11 Shader Model 5.
	/// </summary>
	SM5 = 4,

	/// <summary>
	/// The features set defined by the core capabilities of DirectX 12 Shader Model 6.
	/// </summary>
	SM6 = 5,
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct ShadeTargetAttribute
{
	ShadeTarget target;
};

[__AttributeUsage(_AttributeTargets.Var)]
struct ShadeParamAttribute
{
	string name;
};

[__AttributeUsage(_AttributeTargets.Var)]
struct ShadeColorParamAttribute
{
	string name;
};

#define SHADER_VS(entry) ShaderStage("vertex", #entry)
#define SHADER_HS(entry) ShaderStage("hull", #entry)
#define SHADER_DS(entry) ShaderStage("domain", #entry)
#define SHADER_GS(entry) ShaderStage("geometry", #entry)
#define SHADER_PS(entry) ShaderStage("fragment", #entry)
#define SHADER_CS(entry) ShaderStage("compute", #entry)
#define SHADER_TARGET(target) ShadeTarget(target)
#define SHADER_MACRO(name, ...) ShaderMacroGroup(#name, #__VA_ARGS__)
#define SHADER_PROGRAM(name, ...) [ShaderProgram, __VA_ARGS__] struct name {};
