package com.solar.shaderlanager

import com.google.gson.JsonArray
import com.google.gson.JsonElement
import com.google.gson.JsonNull
import com.google.gson.JsonObject
import com.google.gson.JsonParser
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.EOFException
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.URI
import java.nio.file.Path
import java.util.Locale
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit

class SolarShaderLspProcess(private val process: Process, definitionFiles: List<Path>) : Process() {
    private val definitionUris = definitionFiles.map { fileKey(it.toUri().toString()) }.toSet()
    private val prefix = definitionFiles.joinToString("") { "#include \"${it.toString().replace('\\', '/')}\"\n" }
    private val prefixLines = definitionFiles.size
    private val documents = ConcurrentHashMap<String, Document>()
    private val requests = ConcurrentHashMap<String, Request>()

    private data class Document(val uri: String, var text: String, val injected: Boolean)
    private data class Request(val method: String, val uri: String?, val text: String?, val injected: Boolean)

    private val input = object : InputStream() {
        private var frame = ByteArrayInputStream(ByteArray(0))

        override fun read(): Int {
            val byte = ByteArray(1)
            return if (read(byte, 0, 1) < 0) -1 else byte[0].toInt() and 0xff
        }

        override fun read(bytes: ByteArray, offset: Int, length: Int): Int {
            if (length == 0) return 0
            if (frame.available() == 0) {
                val header = ByteArrayOutputStream()
                var matched = 0
                while (matched < HEADER_END.size) {
                    val next = process.inputStream.read()
                    if (next < 0) {
                        if (header.size() == 0) return -1
                        throw EOFException("Incomplete Slang LSP header.")
                    }
                    header.write(next)
                    matched = if (next == HEADER_END[matched].toInt()) matched + 1 else if (next == 13) 1 else 0
                    if (header.size() > 8192) throw IOException("Slang LSP header is too long.")
                }
                val size = contentLength(header.toByteArray())
                val body = process.inputStream.readNBytes(size)
                if (body.size != size) throw EOFException("Incomplete Slang LSP message.")
                frame = ByteArrayInputStream(encode(fromServer(JsonParser.parseString(body.toString(Charsets.UTF_8)).asJsonObject)))
            }
            return frame.read(bytes, offset, length)
        }

        override fun available() = frame.available().takeIf { it > 0 } ?: process.inputStream.available()
        override fun close() = process.inputStream.close()
    }

    private val output = object : OutputStream() {
        private val header = ByteArrayOutputStream()
        private val body = ByteArrayOutputStream()
        private var matched = 0
        private var size = -1

        override fun write(byte: Int) = write(byteArrayOf(byte.toByte()), 0, 1)

        @Synchronized
        override fun write(bytes: ByteArray, offset: Int, length: Int) {
            var position = offset
            while (position < offset + length) {
                if (size < 0) {
                    val next = bytes[position++].toInt() and 0xff
                    header.write(next)
                    matched = if (next == HEADER_END[matched].toInt()) matched + 1 else if (next == 13) 1 else 0
                    if (header.size() > 8192) throw IOException("Rider LSP header is too long.")
                    if (matched == HEADER_END.size) {
                        size = contentLength(header.toByteArray())
                        header.reset()
                        matched = 0
                    }
                } else {
                    val count = minOf(size - body.size(), offset + length - position)
                    body.write(bytes, position, count)
                    position += count
                    if (body.size() == size) {
                        val message = JsonParser.parseString(body.toString(Charsets.UTF_8)).asJsonObject
                        process.outputStream.write(encode(toServer(message)))
                        body.reset()
                        size = -1
                    }
                }
            }
        }

        override fun flush() = process.outputStream.flush()
        override fun close() = process.outputStream.close()
    }

    private fun toServer(message: JsonObject): JsonObject {
        val method = message.get("method")?.asString ?: return message
        val params = message.getAsJsonObject("params") ?: return message
        val uri = params.getAsJsonObject("textDocument")?.get("uri")?.asString
        val key = uri?.let(::fileKey)
        when (method) {
            "$/cancelRequest" -> {
                params.get("id")?.let { requests.remove(it.toString()) }
                return message
            }
            "textDocument/didOpen" -> {
                val document = params.getAsJsonObject("textDocument")
                val text = document.get("text").asString
                // Definition files keep their original text to avoid mutually injected include cycles.
                val injected = prefixLines > 0 && document.get("languageId")?.asString == "slang" && key !in definitionUris
                documents[key!!] = Document(uri, text, injected)
                if (injected) document.addProperty("text", prefix + text)
                return message
            }
            "textDocument/didChange" -> {
                val document = key?.let { documents[it] } ?: return message
                params.getAsJsonArray("contentChanges").forEach { element ->
                    val change = element.asJsonObject
                    val range = change.getAsJsonObject("range")
                    val text = change.get("text").asString
                    document.text = if (range == null) text else {
                        val start = offsetAt(document.text, range.getAsJsonObject("start"))
                        val end = offsetAt(document.text, range.getAsJsonObject("end"))
                        document.text.substring(0, start) + text + document.text.substring(end)
                    }
                    if (document.injected) {
                        if (range == null) change.addProperty("text", prefix + text)
                        else mapPositions(range, uri, 1)
                    }
                }
                return message
            }
            "textDocument/didSave" -> {
                if (key?.let { documents[it] }?.injected == true && params.has("text")) {
                    params.addProperty("text", prefix + params.get("text").asString)
                }
                return message
            }
            "textDocument/didClose" -> {
                key?.let { documents.remove(it) }
                return message
            }
        }

        val context = if (method == "completionItem/resolve") {
            val data = params.get("data")
            if (data?.isJsonObject == true && data.asJsonObject.has("solarShaderUri")) {
                val envelope = data.asJsonObject
                val completionUri = envelope.get("solarShaderUri").asString
                params.add("data", envelope.get("serverData"))
                Request(method, completionUri, documents[fileKey(completionUri)]?.text, envelope.get("injected").asBoolean)
            } else Request(method, null, null, false)
        } else {
            val document = key?.let { documents[it] }
            Request(method, uri, document?.text, document?.injected == true)
        }
        message.get("id")?.let { requests[it.toString()] = context }
        mapPositions(params, context.uri, 1, context)
        return message
    }

    private fun fromServer(message: JsonObject): JsonObject {
        val method = message.get("method")?.asString
        if (method != null) {
            val params = message.getAsJsonObject("params") ?: return message
            if (method == "textDocument/publishDiagnostics") {
                val uri = params.get("uri").asString
                if (documents[fileKey(uri)]?.injected == true) {
                    val diagnostics = params.getAsJsonArray("diagnostics")
                    diagnostics.forEach { element ->
                        val diagnostic = element.asJsonObject
                        if (diagnostic.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt < prefixLines) {
                            diagnostic.addProperty("message", "SolarShader implicit _LanguageDefine include: ${diagnostic.get("message").asString}")
                        }
                    }
                }
            }
            mapPositions(params, params.get("uri")?.asString, -1)
            return message
        }

        val context = message.get("id")?.let { requests.remove(it.toString()) } ?: return message
        val result = message.get("result") ?: return message
        if (result.isJsonNull) return message
        if (context.method.startsWith("textDocument/semanticTokens/")) {
            if (context.injected && result.isJsonObject) mapSemanticTokens(result.asJsonObject)
            return message
        }
        if (context.injected && context.text != null && context.method in FORMATTING_METHODS && result.isJsonArray &&
            result.asJsonArray.any { it.asJsonObject.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt < prefixLines }) {
            try {
                var formatted = prefix + context.text
                val edits = result.asJsonArray.map { it.asJsonObject }.sortedByDescending {
                    offsetAt(formatted, it.getAsJsonObject("range").getAsJsonObject("start"))
                }
                edits.forEach { edit ->
                    val range = edit.getAsJsonObject("range")
                    val start = offsetAt(formatted, range.getAsJsonObject("start"))
                    val end = offsetAt(formatted, range.getAsJsonObject("end"))
                    formatted = formatted.substring(0, start) + edit.get("newText").asString + formatted.substring(end)
                }
                require(formatted.startsWith(prefix)) { "The formatter changed the synthetic SolarShader include." }
                val text = context.text
                val edit = JsonObject().apply {
                    addProperty("newText", formatted.removePrefix(prefix))
                    add("range", JsonParser.parseString("""{"start":{"line":0,"character":0},"end":{"line":${text.count { it == '\n' }},"character":${text.length - text.lastIndexOf('\n') - 1}}}"""))
                }
                message.add("result", JsonArray().apply { add(edit) })
            } catch (error: IllegalArgumentException) {
                message.remove("result")
                message.add("error", JsonObject().apply {
                    addProperty("code", -32603)
                    addProperty("message", error.message ?: "Cannot map SolarShader formatting edits.")
                })
            }
            return message
        }
        mapPositions(result, context.uri, -1, context)
        if (context.method in setOf("textDocument/completion", "completionItem/resolve") && context.uri != null) {
            val items = when {
                context.method == "completionItem/resolve" -> JsonArray().apply { add(result) }
                result.isJsonArray -> result.asJsonArray
                else -> result.asJsonObject.getAsJsonArray("items")
            }
            items?.forEach { item ->
                val completion = item.asJsonObject
                val data = completion.get("data") ?: JsonNull.INSTANCE
                completion.add("data", JsonObject().apply {
                    addProperty("solarShaderUri", context.uri)
                    addProperty("injected", context.injected)
                    add("serverData", data)
                })
            }
        }
        return message
    }

    private fun mapPositions(value: JsonElement, sourceUri: String?, direction: Int, request: Request? = null) {
        if (value.isJsonArray) {
            value.asJsonArray.forEach { mapPositions(it, sourceUri, direction, request) }
            return
        }
        if (!value.isJsonObject) return
        val objectValue = value.asJsonObject
        val ownUri = objectValue.get("uri")?.takeIf { it.isJsonPrimitive }?.asString
            ?: objectValue.getAsJsonObject("textDocument")?.get("uri")?.asString ?: sourceUri
        val targetUri = objectValue.get("targetUri")?.asString
        val injected = ownUri?.let { uri ->
            if (request?.uri != null && fileKey(uri) == fileKey(request.uri)) request.injected
            else documents[fileKey(uri)]?.injected == true
        } == true
        if (objectValue.has("line") && objectValue.has("character") && injected) {
            val line = objectValue.get("line").asInt
            objectValue.addProperty("line", (line + direction * prefixLines).coerceAtLeast(0))
            if (direction < 0 && line < prefixLines) objectValue.addProperty("character", 0)
            return
        }
        objectValue.entrySet().toList().forEach { (name, child) ->
            when {
                name == "data" || name == "arguments" -> Unit
                name == "originSelectionRange" -> mapPositions(child, sourceUri, direction, request)
                name == "targetRange" || name == "targetSelectionRange" -> mapPositions(child, targetUri, direction, request)
                name == "changes" && child.isJsonObject -> child.asJsonObject.entrySet().forEach { (uri, edits) ->
                    mapPositions(edits, uri, direction, request)
                }
                else -> mapPositions(child, ownUri, direction, request)
            }
        }
    }

    private fun mapSemanticTokens(result: JsonObject) {
        val data = result.getAsJsonArray("data") ?: return
        val mapped = JsonArray()
        var line = 0
        var character = 0
        var previousLine = 0
        var previousCharacter = 0
        for (index in 0 until data.size() step 5) {
            val delta = data[index].asInt
            line += delta
            character = if (delta == 0) character + data[index + 1].asInt else data[index + 1].asInt
            if (line < prefixLines) continue
            val mappedLine = line - prefixLines
            mapped.add(mappedLine - previousLine)
            mapped.add(if (mappedLine == previousLine) character - previousCharacter else character)
            mapped.add(data[index + 2])
            mapped.add(data[index + 3])
            mapped.add(data[index + 4])
            previousLine = mappedLine
            previousCharacter = character
        }
        result.add("data", mapped)
    }

    private fun offsetAt(text: String, position: JsonObject): Int {
        var offset = 0
        repeat(position.get("line").asInt) {
            val newline = text.indexOf('\n', offset)
            require(newline >= 0) { "LSP line is outside the SolarShader document." }
            offset = newline + 1
        }
        val character = position.get("character").asInt
        val end = text.indexOf('\n', offset).let { if (it < 0) text.length else it }
        require(character >= 0 && offset + character <= end) { "LSP character is outside the SolarShader line." }
        return offset + character
    }

    override fun getInputStream() = input
    override fun getOutputStream() = output
    override fun getErrorStream(): InputStream = process.errorStream
    override fun waitFor() = process.waitFor()
    override fun waitFor(timeout: Long, unit: TimeUnit) = process.waitFor(timeout, unit)
    override fun exitValue() = process.exitValue()
    override fun destroy() = process.destroy()
    override fun destroyForcibly(): Process {
        process.destroyForcibly()
        return this
    }
    override fun isAlive() = process.isAlive
    override fun pid() = process.pid()
    override fun toHandle(): ProcessHandle = process.toHandle()
    override fun supportsNormalTermination() = process.supportsNormalTermination()

    companion object {
        private val HEADER_END = "\r\n\r\n".toByteArray(Charsets.US_ASCII)
        private val FORMATTING_METHODS = setOf("textDocument/formatting", "textDocument/rangeFormatting", "textDocument/onTypeFormatting")

        private fun fileKey(uri: String): String {
            val parsed = URI(uri)
            return if (parsed.scheme == "file") "${parsed.authority.orEmpty()}${parsed.path}".lowercase(Locale.ROOT) else uri
        }

        private fun contentLength(header: ByteArray): Int = header.toString(Charsets.US_ASCII).lineSequence()
            .firstOrNull { it.substringBefore(':').equals("Content-Length", true) }
            ?.substringAfter(':')?.trim()?.toIntOrNull()?.takeIf { it > 0 }
            ?: throw IOException("Missing or invalid LSP Content-Length.")

        private fun encode(message: JsonObject): ByteArray {
            val bytes = message.toString().toByteArray(Charsets.UTF_8)
            return "Content-Length: ${bytes.size}\r\n\r\n".toByteArray(Charsets.US_ASCII) + bytes
        }
    }
}
