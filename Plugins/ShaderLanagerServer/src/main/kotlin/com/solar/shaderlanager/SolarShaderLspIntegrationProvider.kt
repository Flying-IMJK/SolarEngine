package com.solar.shaderlanager

import com.intellij.execution.ExecutionException
import com.intellij.execution.configurations.GeneralCommandLine
import com.intellij.execution.process.CapturingProcessHandler
import com.intellij.execution.process.OSProcessHandler
import com.intellij.openapi.components.service
import com.intellij.openapi.editor.DefaultLanguageHighlighterColors
import com.intellij.openapi.editor.colors.TextAttributesKey
import com.intellij.openapi.project.Project
import com.intellij.openapi.util.Key
import com.intellij.openapi.util.text.StringUtil
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.platform.lsp.api.LspClient
import com.intellij.platform.lsp.api.LspIntegrationProvider
import com.intellij.platform.lsp.api.ProjectWideLspClientDescriptor
import com.intellij.platform.lsp.api.customization.LspCustomization
import com.intellij.platform.lsp.api.customization.LspSemanticTokensSupport
import com.intellij.platform.lsp.api.lsWidget.LspClientWidgetItem
import com.intellij.psi.PsiFile
import com.intellij.testFramework.LightVirtualFile
import com.intellij.util.io.BaseOutputReader
import org.eclipse.lsp4j.ConfigurationItem
import org.eclipse.lsp4j.SemanticTokenTypes
import java.nio.file.Path
import java.util.concurrent.ConcurrentHashMap

class SolarShaderLspIntegrationProvider : LspIntegrationProvider {
    override fun fileOpened(project: Project, file: VirtualFile, clientStarter: LspIntegrationProvider.LspClientStarter) {
        if (file.fileType != SolarShaderFileType || file.getUserData(SolarShaderLspClientDescriptor.BUILTIN_URI) != null ||
            !project.service<SolarShaderSettings>().isValid) return
        val server = service<SolarShaderServer>()
        if (server.isAvailable()) {
            clientStarter.ensureClientStarted(SolarShaderLspClientDescriptor(project))
        } else {
            server.ensureDownloaded(project)
        }
    }

    override fun createWidgetItem(lspClient: LspClient, currentFile: VirtualFile?) =
        LspClientWidgetItem(lspClient, currentFile, SolarShaderFileType.icon, SolarShaderConfigurable::class.java)
}

class SolarShaderLspClientDescriptor(project: Project) : ProjectWideLspClientDescriptor(project, "SolarShader") {
    private val configuration = project.service<SolarShaderSettings>().configuration
    private val definitionFiles = project.service<SolarShaderSettings>().definitionFiles
    private val builtinFiles = ConcurrentHashMap<String, VirtualFile>()

    override fun isSupportedFile(file: VirtualFile) = file.fileType == SolarShaderFileType && file.getUserData(BUILTIN_URI) == null
    override fun getLanguageId(file: VirtualFile) = "slang"
    override fun getFileUri(file: VirtualFile) = file.getUserData(BUILTIN_URI) ?: super.getFileUri(file)

    override fun findFileByUri(fileUri: String): VirtualFile? {
        if (!fileUri.startsWith("slang-synth:")) return super.findFileByUri(fileUri)
        val module = when (fileUri) {
            "slang-synth://core/core.builtin" -> "core"
            "slang-synth://glsl/glsl.builtin" -> "glsl"
            else -> {
                LOG.warn("Unknown SolarShader builtin URI: $fileUri")
                return null
            }
        }
        builtinFiles[fileUri]?.let { return it }
        val file = try {
            val commandLine = createCommandLine().withParameters("--print-builtin-module", module).withCharset(Charsets.UTF_8)
            val output = CapturingProcessHandler(commandLine).runProcess(10000, true)
            if (output.isTimeout || output.isCancelled || output.exitCode != 0 || output.stdout.isBlank()) {
                LOG.warn("Cannot load SolarShader builtin module $module: exit=${output.exitCode}, timeout=${output.isTimeout}, ${output.stderr}")
                return null
            }
            LightVirtualFile("$module.builtin", SolarShaderFileType, StringUtil.convertLineSeparators(output.stdout)).apply {
                charset = Charsets.UTF_8
                putUserData(BUILTIN_URI, fileUri)
                isWritable = false
            }
        } catch (e: ExecutionException) {
            LOG.warn("Cannot load SolarShader builtin module $module", e)
            return null
        }
        return builtinFiles.putIfAbsent(fileUri, file) ?: file
    }

    override val lspCustomization = object : LspCustomization() {
        override val semanticTokensCustomizer = object : LspSemanticTokensSupport() {
            override fun shouldAskServerForSemanticTokens(psiFile: PsiFile) = psiFile.fileType == SolarShaderFileType

            override fun getTextAttributesKey(tokenType: String, modifiers: List<String>): TextAttributesKey? = when (tokenType) {
                SemanticTokenTypes.Type, SemanticTokenTypes.Struct, SemanticTokenTypes.TypeParameter ->
                    DefaultLanguageHighlighterColors.CLASS_NAME
                SemanticTokenTypes.EnumMember -> DefaultLanguageHighlighterColors.STATIC_FIELD
                SemanticTokenTypes.Macro -> DefaultLanguageHighlighterColors.METADATA
                else -> super.getTextAttributesKey(tokenType, modifiers)
            }
        }
    }

    override fun createCommandLine(): GeneralCommandLine {
        val basePath = project.basePath ?: throw ExecutionException("SolarShader settings require a project directory.")
        val server = service<SolarShaderServer>()
        if (!server.isAvailable()) {
            throw ExecutionException("Slang ${SolarShaderServer.VERSION} has not been downloaded successfully.")
        }
        return GeneralCommandLine(server.executable.toString()).withWorkDirectory(basePath)
    }

    override fun startServerProcess(): OSProcessHandler {
        val commandLine = createCommandLine().withCharset(Charsets.UTF_8)
        val process = SolarShaderLspProcess(commandLine.createProcess(), definitionFiles)
        return object : OSProcessHandler(process, commandLine.commandLineString, Charsets.UTF_8) {
            override fun readerOptions() = object : BaseOutputReader.Options() {
                override fun policy() = BaseOutputReader.Options.forMostlySilentProcess().policy()
                override fun splitToLines() = false
            }
        }
    }

    override fun getWorkspaceConfiguration(item: ConfigurationItem): Any? {
        return when (item.section) {
            "slang.predefinedMacros" -> configuration.predefinedMacros
            "slang.additionalSearchPaths" -> configuration.searchPaths.map { entry ->
                val path = Path.of(entry)
                if (path.isAbsolute) path.normalize().toString()
                else {
                    val basePath = project.basePath
                        ?: throw IllegalStateException("SolarShader search paths require a project directory.")
                    Path.of(basePath).resolve(path).normalize().toString()
                }
            }
            else -> super.getWorkspaceConfiguration(item)
        }
    }

    companion object {
        val BUILTIN_URI: Key<String> = Key.create("solarshader.builtin.uri")
    }
}
