package com.solar.shaderlanager

import com.intellij.notification.NotificationGroupManager
import com.intellij.notification.NotificationType
import com.intellij.openapi.Disposable
import com.intellij.openapi.components.Service
import com.intellij.openapi.components.service
import com.intellij.openapi.project.DumbAware
import com.intellij.openapi.project.Project
import com.intellij.openapi.startup.ProjectActivity
import com.intellij.openapi.util.JDOMUtil
import com.intellij.openapi.util.io.FileUtil
import com.intellij.openapi.util.text.StringUtil
import com.intellij.openapi.vfs.LocalFileSystem
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.openapi.vfs.VirtualFileManager
import com.intellij.openapi.vfs.newvfs.BulkFileListener
import com.intellij.openapi.vfs.newvfs.events.VFileCreateEvent
import com.intellij.openapi.vfs.newvfs.events.VFileEvent
import com.intellij.openapi.vfs.newvfs.events.VFileMoveEvent
import com.intellij.openapi.vfs.newvfs.events.VFilePropertyChangeEvent
import com.intellij.platform.lsp.api.LspClientManager
import com.intellij.util.Alarm
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.jdom.JDOMException
import java.io.IOException
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.StandardOpenOption
import java.util.concurrent.atomic.AtomicBoolean

internal fun findSolarShaderDefinitionFiles(directories: List<Path>): List<Path> {
    val files = linkedSetOf<Path>()
    directories.forEach { directory ->
        if (Files.isDirectory(directory)) {
            Files.list(directory).use { paths ->
                paths.filter { Files.isRegularFile(it) && it.fileName.toString().endsWith(".slangh", true) }
                    .sorted(compareBy { it.fileName.toString() })
                    .forEach { files.add(it.toRealPath()) }
            }
        }
    }
    return files.toList()
}

@Service(Service.Level.PROJECT)
class SolarShaderSettings(private val project: Project) : Disposable {
    data class Configuration(
        var searchPaths: MutableList<String> = mutableListOf(),
        var predefinedMacros: MutableList<String> = mutableListOf(),
    ) {
        fun resolveSearchPaths(projectDirectory: Path): List<String> = searchPaths.map { entry ->
            // Slang matches includes to open documents case-sensitively. Rider lowercases the drive in file URIs.
            val path = projectDirectory.resolve(entry).normalize().toString()
            path.replaceFirstChar { it.lowercaseChar() }
        }
    }

    @Volatile
    var configuration = Configuration()
        private set

    @Volatile
    var definitionFiles: List<Path> = emptyList()
        private set

    @Volatile
    private var definitionDirectories: List<Path> = emptyList()
    @Volatile
    private var watchedRoots: Set<LocalFileSystem.WatchRequest> = emptySet()
    @Volatile
    private var disposed = false
    private val definitionsChanged = AtomicBoolean()
    private var loadError: String? = null

    @Volatile
    var isValid = false
        private set

    val configFile: Path? = project.basePath?.let { Path.of(it).resolve(FILE_NAME) }
    private val reloadAlarm = Alarm(Alarm.ThreadToUse.POOLED_THREAD, this)

    init {
        project.messageBus.connect(this).subscribe(VirtualFileManager.VFS_CHANGES, object : BulkFileListener {
            override fun after(events: List<VFileEvent>) {
                val path = configFile?.let { FileUtil.toSystemIndependentName(it.toString()) } ?: return
                val configChanged = events.any { event ->
                    FileUtil.pathsEqual(event.path, path) ||
                    event is VFileMoveEvent && FileUtil.pathsEqual(event.oldPath, path) ||
                    event is VFilePropertyChangeEvent && event.propertyName == VirtualFile.PROP_NAME &&
                    FileUtil.pathsEqual(event.oldPath, path)
                }
                val headersChanged = events.any { event ->
                    val directory = event.file?.isDirectory == true || event is VFileCreateEvent && event.isDirectory
                    val paths = mutableListOf(event.path)
                    if (event is VFileMoveEvent) paths.add(event.oldPath)
                    if (event is VFilePropertyChangeEvent && event.propertyName == VirtualFile.PROP_NAME) paths.add(event.oldPath)
                    paths.any { changed -> definitionDirectories.any { root ->
                        val rootPath = FileUtil.toSystemIndependentName(root.toString())
                        !directory && changed.endsWith(".slangh", true) && FileUtil.pathsEqual(Path.of(changed).parent?.toString(), rootPath) ||
                        directory && FileUtil.isAncestor(changed, rootPath, false)
                    } }
                }
                if (headersChanged) definitionsChanged.set(true)
                if (configChanged || headersChanged) {
                    reloadAlarm.cancelAllRequests()
                    reloadAlarm.addRequest({ reload() }, 200)
                }
            }
        })
        reload(false)
    }

    @Synchronized
    private fun reload(restartClients: Boolean = true) {
        if (project.isDisposed || disposed) return
        val previous = configuration
        val previousFiles = definitionFiles
        val previousDirectories = definitionDirectories
        val refreshDefinitions = definitionsChanged.getAndSet(false)
        val previousError = loadError
        try {
            val file = configFile ?: throw IllegalArgumentException("SolarShader settings require a project directory.")
            require(!Files.notExists(file)) { "Configuration file is missing. Use Generate configuration file in Settings | Languages & Frameworks | SolarShader." }
            require(Files.isRegularFile(file)) { "Configuration path is not a regular file: $file" }
            val root = JDOMUtil.load(file)
            require(root.name == "SolarShaderLanagerConfig") { "Expected <SolarShaderLanagerConfig> as the XML root." }
            require(root.textTrim.isEmpty()) { "Configuration values must be inside their XML elements." }
            require(root.children.map { it.name }.sorted() == listOf("predefinedMacros", "searchPaths")) {
                "Expected exactly one searchPaths and predefinedMacros element. Server paths and versions are managed by the plugin."
            }
            require(root.namespaceURI.isEmpty() && root.children.all { field ->
                field.namespaceURI.isEmpty() && field.children.all { it.namespaceURI.isEmpty() }
            }) { "Configuration elements must not use XML namespaces." }
            require(root.attributes.isEmpty() && root.children.all { field ->
                field.attributes.isEmpty() && field.children.all { it.attributes.isEmpty() }
            }) { "Configuration elements must use text values, without XML attributes." }
            val paths = root.getChild("searchPaths")!!
            require(paths.textTrim.isEmpty() && paths.children.all { it.name == "path" && it.children.isEmpty() && it.textTrim.isNotEmpty() }) {
                "searchPaths must contain non-empty <path> entries."
            }
            val macros = root.getChild("predefinedMacros")!!
            require(macros.textTrim.isEmpty() && macros.children.all { it.name == "macro" && it.children.isEmpty() && it.textTrim.isNotEmpty() }) {
                "predefinedMacros must contain non-empty <macro> entries."
            }
            val loaded = Configuration(paths.children.map { it.textTrim }.toMutableList(),
                                       macros.children.map { it.textTrim }.toMutableList())
            validate(loaded)
            val directories = loaded.searchPaths.map { file.parent.resolve(it).normalize().resolve("Shaders/_LanguageDefine") }
            val files = findSolarShaderDefinitionFiles(directories)
            configuration = loaded
            definitionDirectories = directories
            definitionFiles = files
            loadError = null
            isValid = true
        } catch (error: Exception) {
            if (error !is IOException && error !is JDOMException && error !is IllegalArgumentException) throw error
            configuration = Configuration()
            definitionDirectories = emptyList()
            definitionFiles = emptyList()
            loadError = "$FILE_NAME: ${error.message ?: error.javaClass.simpleName}"
            isValid = false
        }
        if (definitionDirectories != previousDirectories) {
            val local = LocalFileSystem.getInstance()
            watchedRoots = local.replaceWatchedRoots(watchedRoots, emptyList(),
                                                    definitionDirectories.flatMap { listOf(it.toString(), it.parent.toString()) })
            if (disposed) {
                local.removeWatchedRoots(watchedRoots)
                watchedRoots = emptySet()
                return
            }
        }
        if (definitionDirectories != previousDirectories || definitionFiles != previousFiles || refreshDefinitions) {
            val local = LocalFileSystem.getInstance()
            definitionDirectories.forEach { directory ->
                // Cache directories, including empty ones, so external header changes produce VFS events.
                val existing = generateSequence(directory) { it.parent }.firstOrNull { Files.isDirectory(it) }
                if (existing != null) local.refreshAndFindFileByNioFile(existing)?.children
            }
        }
        val message = loadError
        if (message != null && message != previousError && !project.isDefault) {
            NotificationGroupManager.getInstance().getNotificationGroup("SolarShader Configuration")
                .createNotification("SolarShader language service is disabled", StringUtil.escapeXmlEntities(message), NotificationType.WARNING)
                .notify(project)
        }
        if (restartClients && !project.isDefault && !project.isDisposed &&
            (configuration != previous || loadError != previousError || definitionFiles != previousFiles || refreshDefinitions)) {
            LspClientManager.getInstance(project).stopAndRestartClientsIfNeeded(SolarShaderLspIntegrationProvider::class.java)
        }
    }

    private fun validate(settings: Configuration) {
        val directory = configFile?.parent ?: throw IllegalArgumentException("SolarShader settings require a project directory.")
        settings.searchPaths.forEach { entry ->
            require(entry.isNotBlank()) { "Search paths must not be empty." }
            directory.resolve(entry)
        }
        require(settings.predefinedMacros.all { it.isNotBlank() }) { "Predefined macros must not be empty." }
    }

    @Synchronized
    fun generateConfiguration() {
        val file = configFile ?: throw IOException("SolarShader settings require a project directory.")
        val template = """
            <SolarShaderLanagerConfig>
              <searchPaths />
              <predefinedMacros />
            </SolarShaderLanagerConfig>
        """.trimIndent() + "\n"
        Files.writeString(file, template, Charsets.UTF_8, StandardOpenOption.CREATE_NEW, StandardOpenOption.WRITE)
        reload()
        LocalFileSystem.getInstance().refreshAndFindFileByNioFile(file)
    }

    override fun dispose() {
        disposed = true
        LocalFileSystem.getInstance().removeWatchedRoots(watchedRoots)
        watchedRoots = emptySet()
    }

    companion object {
        const val FILE_NAME = "SolarShaderLanagerConfig.xml"
    }
}

class SolarShaderProjectActivity : ProjectActivity, DumbAware {
    override suspend fun execute(project: Project) {
        withContext(Dispatchers.IO) {
            project.service<SolarShaderSettings>()
        }
    }
}
