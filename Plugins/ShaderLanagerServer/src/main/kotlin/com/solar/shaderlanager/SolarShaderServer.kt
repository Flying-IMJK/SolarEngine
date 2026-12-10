package com.solar.shaderlanager

import com.intellij.notification.NotificationAction
import com.intellij.notification.NotificationGroupManager
import com.intellij.notification.NotificationType
import com.intellij.openapi.application.PathManager
import com.intellij.openapi.components.Service
import com.intellij.openapi.progress.ProgressIndicator
import com.intellij.openapi.progress.Task
import com.intellij.openapi.project.Project
import com.intellij.openapi.project.ProjectManager
import com.intellij.openapi.util.SystemInfoRt
import com.intellij.openapi.util.text.StringUtil
import com.intellij.platform.lsp.api.LspClientManager
import com.intellij.util.io.Decompressor
import com.intellij.util.io.HttpRequests
import java.io.IOException
import java.nio.file.Files
import java.nio.file.Path
import java.util.concurrent.atomic.AtomicBoolean

@Service(Service.Level.APP)
class SolarShaderServer {
    private val directory = PathManager.getSystemDir().resolve("SolarShaderLanager/slang/$VERSION")
    val executable: Path = directory.resolve("bin/slangd.exe")
    private val downloading = AtomicBoolean()

    @Volatile
    private var downloadError: String? = null

    fun isAvailable() = REQUIRED_FILES.all { Files.isRegularFile(directory.resolve(it)) }

    fun ensureDownloaded(project: Project) {
        if (project.isDisposed) return
        if (downloadError != null) return
        if (!downloading.compareAndSet(false, true)) return
        object : Task.Backgroundable(project, "Downloading SolarShader Slang $VERSION", true) {
            override fun run(indicator: ProgressIndicator) {
                if (!SystemInfoRt.isWindows || System.getProperty("os.arch").lowercase() !in setOf("amd64", "x86_64")) {
                    throw IOException("SolarShader currently supports automatic Slang installation on Windows x64 only.")
                }
                if (isAvailable()) return
                Files.createDirectories(directory.parent)
                val temporary = Files.createTempDirectory(directory.parent, "$VERSION-download-")
                try {
                    val archive = temporary.resolve("slang.zip")
                    indicator.text = "Connecting to GitHub for Slang $VERSION"
                    indicator.isIndeterminate = true
                    indicator.text2 = "Waiting for the download connection"
                    HttpRequests.request(DOWNLOAD_URL).connectTimeout(30000).readTimeout(30000).connect { request ->
                        val total = request.connection.contentLengthLong
                        indicator.checkCanceled()
                        indicator.text = "Downloading Slang $VERSION"
                        indicator.isIndeterminate = total <= 0
                        indicator.fraction = 0.0
                        indicator.text2 = if (total > 0) "0% (0 B / ${StringUtil.formatFileSize(total)})" else "0 B downloaded"
                        var downloaded = 0L
                        var nextUpdate = 0L
                        request.inputStream.use { input ->
                            Files.newOutputStream(archive).use { output ->
                                val buffer = ByteArray(64 * 1024)
                                while (true) {
                                    indicator.checkCanceled()
                                    val count = input.read(buffer)
                                    if (count < 0) break
                                    output.write(buffer, 0, count)
                                    downloaded += count
                                    val now = System.nanoTime()
                                    if (now >= nextUpdate || downloaded == total) {
                                        if (total > 0) {
                                            val fraction = (downloaded.toDouble() / total).coerceAtMost(1.0)
                                            indicator.fraction = fraction
                                            indicator.text2 = "${(fraction * 100).toInt()}% (${StringUtil.formatFileSize(downloaded)} / ${StringUtil.formatFileSize(total)})"
                                        } else {
                                            indicator.text2 = "${StringUtil.formatFileSize(downloaded)} downloaded"
                                        }
                                        nextUpdate = now + 100_000_000
                                    }
                                }
                            }
                        }
                        if (total > 0 && downloaded != total) {
                            throw IOException("Incomplete Slang download: received $downloaded of $total bytes.")
                        }
                    }
                    indicator.checkCanceled()
                    indicator.text = "Extracting Slang $VERSION"
                    indicator.isIndeterminate = true
                    indicator.text2 = "Unpacking the server and its libraries"
                    val extracted = temporary.resolve("package")
                    Decompressor.Zip(archive).postProcessor { _: Path -> indicator.checkCanceled() }.extract(extracted)
                    if (!REQUIRED_FILES.all { Files.isRegularFile(extracted.resolve(it)) }) {
                        throw IOException("The Slang $VERSION package does not contain the required server files and libraries.")
                    }
                    indicator.checkCanceled()
                    indicator.text = "Installing Slang $VERSION"
                    indicator.text2 = "Preparing the server cache"
                    if (Files.exists(directory)) {
                        Files.walk(directory).use { paths -> paths.sorted(Comparator.reverseOrder()).forEach(Files::delete) }
                    }
                    Files.move(extracted, directory)
                } finally {
                    Files.walk(temporary).use { paths -> paths.sorted(Comparator.reverseOrder()).forEach(Files::delete) }
                }
            }

            override fun onSuccess() {
                ProjectManager.getInstance().openProjects.forEach { project ->
                    if (!project.isDisposed) {
                        LspClientManager.getInstance(project).startClientsIfNeeded(SolarShaderLspIntegrationProvider::class.java)
                    }
                }
            }

            override fun onThrowable(error: Throwable) {
                val message = error.message ?: error.javaClass.simpleName
                downloadError = message
                notifyFailure(project, message)
            }

            override fun onCancel() {
                if (project.isDisposed) return
                val message = "Slang $VERSION download was cancelled."
                downloadError = message
                notifyFailure(project, message)
            }

            override fun onFinished() {
                downloading.set(false)
            }
        }.queue()
    }

    private fun notifyFailure(project: Project, message: String) {
        if (project.isDisposed) return
        NotificationGroupManager.getInstance().getNotificationGroup("SolarShader Configuration")
            .createNotification("Cannot prepare Slang $VERSION", StringUtil.escapeXmlEntities(message), NotificationType.ERROR)
            .addAction(NotificationAction.createSimpleExpiring("Retry") {
                downloadError = null
                ensureDownloaded(project)
            })
            .notify(project)
    }

    companion object {
        // Matches SolarEngine/Src/Libraries/slang/include/slang-tag-version.h.
        const val VERSION = "2026.18"
        private val REQUIRED_FILES = listOf("bin/slangd.exe", "bin/slang.dll", "bin/slang-compiler.dll",
                                            "bin/slang-glsl-module.dll", "bin/slang-rt.dll")
        private const val DOWNLOAD_URL = "https://github.com/shader-slang/slang/releases/download/v$VERSION/slang-$VERSION-windows-x86_64.zip"
    }
}
