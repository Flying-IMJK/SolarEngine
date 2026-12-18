package com.solar.shaderlanager

import com.google.gson.JsonArray
import com.google.gson.JsonObject
import com.google.gson.JsonParser
import org.junit.Test
import org.junit.Assume.assumeTrue
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.io.OutputStream
import java.net.URI
import java.nio.file.Path
import java.nio.file.Files
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.zip.ZipFile
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class SolarShaderLspProcessTest {
    private val header = Path.of(System.getProperty("java.io.tmpdir")).resolve("SolarBuiltins/ProgramCommon.slangh")
    private val uri = "file:///d%3A/project/Shader.material"

    @Test(timeout = 60000)
    fun officialSlangResolvesImplicitHeadersNestedIncludesAndUnsavedSource() {
        val archive = Path.of(".tools/slang-2026.18-windows-x86_64.zip")
        assumeTrue("Requires the official Slang 2026.18 Windows x64 archive in .tools", Files.isRegularFile(archive))
        val temporary = Files.createTempDirectory(Path.of(".tools").toAbsolutePath(), "builtin-protocol-")
        var raw: Process? = null
        val timeout = Executors.newSingleThreadScheduledExecutor()
        try {
            ZipFile(archive.toFile()).use { zip ->
                zip.entries().asSequence().filter { it.name.startsWith("bin/") && !it.isDirectory }.forEach { entry ->
                    val target = temporary.resolve(entry.name).normalize()
                    require(target.startsWith(temporary))
                    Files.createDirectories(target.parent)
                    zip.getInputStream(entry).use { Files.copy(it, target) }
                }
            }
            val directory = temporary.resolve("Shaders/_LanguageDefine")
            Files.createDirectories(directory)
            val header = directory.resolve("Types.slangh")
            val commonText = """
                #ifndef SOLAR_TYPES
                #define SOLAR_TYPES
                [__AttributeUsage(_AttributeTargets.Struct)]
                struct ShaderProgramAttribute {};
                [__AttributeUsage(_AttributeTargets.Struct)]
                struct ShaderStageAttribute { string stage; string entry; };
                enum ShadeTarget
                {
                    SM6 = 5,
                };
                #endif
            """.trimIndent() + "\n"
            Files.writeString(header, commonText)
            val macros = directory.resolve("Macros.slangh")
            Files.writeString(macros, "#ifndef SOLAR_MACROS\n#define SOLAR_MACROS\n#define SHADER_PROGRAM(name, ...) [ShaderProgram, __VA_ARGS__] struct name {};\n#define PROGRAM_VS(entry) ShaderStage(\"vertex\", #entry)\n#endif\n")
            val definitions = findSolarShaderDefinitionFiles(listOf(directory))
            val text = """
                // 中文 😀
                SHADER_PROGRAM(Demo, PROGRAM_VS(VS_Main))
                float4 VS_Main(float3 position : POSITION) : SV_Position
                {
                    return float4(position, 1.0);
                }
                ShadeTarget target = ShadeTarget.SM6;
            """.trimIndent() + "\n"
            val file = temporary.resolve("NoInclude.material")
            Files.writeString(file, text)
            val fileUri = file.toUri().toString()
            val engine = temporary.resolve("Engine")
            val shaders = Files.createDirectories(engine.resolve("Shaders"))
            val lighting = Files.writeString(shaders.resolve("Lighting.slangh"),
                "#include \"Shaders/GBuffer.slangh\"\n\nfloat GetLighting() { return 1.0; }\n")
            val gBuffer = Files.writeString(shaders.resolve("GBuffer.slangh"),
                "\n\nfloat SampleGBuffer() { return 2.0; }\n")
            val configuration = SolarShaderSettings.Configuration(mutableListOf(engine.toString().replaceFirstChar { it.uppercaseChar() }))
            val searchPaths = JsonArray()
            configuration.resolveSearchPaths(temporary).forEach { searchPaths.add(it) }
            raw = ProcessBuilder(temporary.resolve("bin/slangd.exe").toString()).directory(temporary.toFile()).start()
            val server = raw
            timeout.schedule({ server.destroyForcibly() }, 45, TimeUnit.SECONDS)
            val process = SolarShaderLspProcess(server, definitions)
            fun await(id: Int?): JsonObject {
                while (true) {
                    val message = receive(process.inputStream)
                    if (message.get("method")?.asString == "workspace/configuration") {
                        val result = message.getAsJsonObject("params").getAsJsonArray("items").map { item ->
                            when (item.asJsonObject.get("section").asString) {
                                "slang.predefinedMacros" -> "[]"
                                "slang.additionalSearchPaths" -> searchPaths.toString()
                                "slang.searchInAllWorkspaceDirectories", "slang.format.enableFormatOnType" -> "false"
                                else -> "null"
                            }
                        }.joinToString(",", "[", "]")
                        send(process, """{"id":${message.get("id")},"result":$result}""")
                    } else if (id == null && message.get("method")?.asString == "textDocument/publishDiagnostics" &&
                        URI(message.getAsJsonObject("params").get("uri").asString).path.equals(URI(fileUri).path, true)) {
                        return message
                    } else if (message.has("method") && message.has("id")) {
                        send(process, """{"id":${message.get("id")},"result":null}""")
                    } else if (id != null && message.get("id")?.asInt == id) {
                        assertFalse(message.has("error"), message.toString())
                        return message
                    }
                }
            }
            send(process, """{"id":100,"method":"initialize","params":{"processId":null,"rootUri":"${temporary.toUri()}","capabilities":{"workspace":{"configuration":true}}}}""")
            await(100)
            send(process, """{"method":"initialized","params":{}}""")
            definitions.forEach { definition ->
                val document = JsonObject().apply {
                    addProperty("uri", definition.toUri().toString())
                    addProperty("languageId", "slang")
                    addProperty("version", 1)
                    addProperty("text", Files.readString(definition))
                }
                send(process, """{"method":"textDocument/didOpen","params":{"textDocument":$document}}""")
            }
            val document = JsonObject().apply {
                addProperty("uri", fileUri)
                addProperty("languageId", "slang")
                addProperty("version", 1)
                addProperty("text", text)
            }
            send(process, """{"method":"textDocument/didOpen","params":{"textDocument":$document}}""")
            send(process, """{"id":101,"method":"textDocument/definition","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":6,"character":2}}}""")
            val type = await(101).getAsJsonArray("result")[0].asJsonObject
            assertEquals(header.toUri().path.lowercase(), URI(type.get("uri").asString).path.lowercase())
            assertEquals(commonText.lines().indexOfFirst { it == "enum ShadeTarget" }, type.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
            send(process, """{"id":102,"method":"textDocument/definition","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":1,"character":4}}}""")
            assertEquals(macros.toUri().path.lowercase(), URI(await(102).getAsJsonArray("result")[0].asJsonObject.get("uri").asString).path.lowercase())
            send(process, """{"id":103,"method":"textDocument/definition","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":4,"character":20}}}""")
            val parameter = await(103).getAsJsonArray("result")[0].asJsonObject
            assertEquals(2, parameter.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
            send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$fileUri","version":2},"contentChanges":[{"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},"text":"\n"}]}}""")
            send(process, """{"id":104,"method":"textDocument/definition","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":5,"character":20}}}""")
            assertEquals(3, await(104).getAsJsonArray("result")[0].asJsonObject.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
            send(process, """{"id":105,"method":"textDocument/semanticTokens/full","params":{"textDocument":{"uri":"$fileUri"}}}""")
            val tokens = await(105).getAsJsonObject("result").getAsJsonArray("data")
            var line = 0
            var character = 0
            var enumFound = false
            for (index in 0 until tokens.size() step 5) {
                val delta = tokens[index].asInt
                line += delta
                character = if (delta == 0) character + tokens[index + 1].asInt else tokens[index + 1].asInt
                if (line == 7 && character == 0 && tokens[index + 2].asInt == "ShadeTarget".length) enumFound = true
            }
            assertTrue(enumFound, tokens.toString())
            val completionText = JsonObject().apply { addProperty("text", "\n" + text + "ShadeT") }
            send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$fileUri","version":3},"contentChanges":[$completionText]}}""")
            send(process, """{"id":106,"method":"textDocument/completion","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":8,"character":6}}}""")
            val completion = await(106).get("result")
            val items = if (completion.isJsonArray) completion.asJsonArray else completion.asJsonObject.getAsJsonArray("items")
            val enumItem = items.first { it.asJsonObject.get("label").asString == "ShadeTarget" }.asJsonObject
            send(process, """{"id":107,"method":"completionItem/resolve","params":$enumItem}""")
            assertEquals("ShadeTarget", await(107).getAsJsonObject("result").get("label").asString)
            val explicitInclude = "#include \"${header.toString().replace('\\', '/')}\"\n"
            val invalid = JsonObject().apply { addProperty("text", explicitInclude + text + "float broken = unknownSolarValue;\n") }
            send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$fileUri","version":4},"contentChanges":[$invalid]}}""")
            var unknownReported = false
            while (!unknownReported) {
                val diagnostics = await(null).getAsJsonObject("params").getAsJsonArray("diagnostics")
                assertFalse(diagnostics.any { it.asJsonObject.get("message").asString.contains("already defined") }, diagnostics.toString())
                val unknown = diagnostics.firstOrNull { it.asJsonObject.get("message").asString.contains("unknownSolarValue") }
                if (unknown != null) {
                    val start = unknown.asJsonObject.getAsJsonObject("range").getAsJsonObject("start")
                    assertEquals(8, start.get("line").asInt)
                    assertEquals(15, start.get("character").asInt)
                    unknownReported = true
                }
            }
            // Exercise both direct and nested includes before and after opening the target in Rider.
            val call = "float PS_Directional() { return GetLighting() + SampleGBuffer(); }"
            val source = JsonObject().apply {
                addProperty("text", "#include \"Shaders/Lighting.slangh\"\n$call\n")
            }
            send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$fileUri","version":5},"contentChanges":[$source]}}""")
            var id = 108
            for ((target, symbol) in listOf(lighting to "GetLighting", gBuffer to "SampleGBuffer")) {
                val column = call.indexOf(symbol)
                for (opened in listOf(false, true)) {
                    if (opened) {
                        val openedDocument = JsonObject().apply {
                            val path = target.toString().replaceFirstChar { it.lowercaseChar() }
                            addProperty("uri", Path.of(path).toUri().toString())
                            addProperty("languageId", "slang")
                            addProperty("version", 1)
                            addProperty("text", "\n" + Files.readString(target))
                        }
                        send(process, """{"method":"textDocument/didOpen","params":{"textDocument":$openedDocument}}""")
                    }
                    send(process, """{"id":$id,"method":"textDocument/definition","params":{"textDocument":{"uri":"$fileUri"},"position":{"line":1,"character":$column}}}""")
                    val location = await(id).getAsJsonArray("result").single().asJsonObject
                    assertEquals(target, Path.of(URI(location.get("uri").asString)))
                    val expectedLine = if (opened) 3 else 2
                    assertEquals(expectedLine, location.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt, symbol)
                    id++
                }
            }
            assertEquals(text, Files.readString(file))
        } finally {
            raw?.destroyForcibly()?.waitFor(5, TimeUnit.SECONDS)
            timeout.shutdownNow()
            Files.walk(temporary).use { paths -> paths.sorted(Comparator.reverseOrder()).forEach(Files::delete) }
        }
    }

    @Test
    fun multipleHeadersKeepDefinitionFilesOriginalAndTranslateAllInsertedLines() {
        val server = WireProcess()
        val second = header.resolveSibling("Attributes.slangh")
        val definitions = listOf(header, second)
        val process = SolarShaderLspProcess(server, definitions)
        definitions.forEach { definition ->
            server.sent.reset()
            send(process, """{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"${definition.toUri()}","languageId":"slang","text":"struct Builtin {};"}}}""")
            assertEquals("struct Builtin {};", receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonObject("textDocument").get("text").asString)
        }
        server.sent.reset()
        open(process)
        val analyzed = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonObject("textDocument").get("text").asString
        val prefixes = definitions.map { "#include \"${it.toString().replace('\\', '/')}\"\n" }
        assertEquals(prefixes.joinToString("") + "struct Data {\n};", analyzed)
        server.sent.reset()
        send(process, """{"id":20,"method":"textDocument/definition","params":{"textDocument":{"uri":"$uri"},"position":{"line":1,"character":1}}}""")
        assertEquals(3, receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonObject("position").get("line").asInt)
        server.reply("""{"id":20,"result":[{"uri":"$uri","range":{"start":{"line":2,"character":7},"end":{"line":2,"character":11}}}]}""")
        assertEquals(0, receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        server.reply("""{"method":"textDocument/publishDiagnostics","params":{"uri":"$uri","diagnostics":[{"range":{"start":{"line":1,"character":8},"end":{"line":1,"character":9}},"message":"missing"}]}}""")
        val diagnostic = receive(process.inputStream).getAsJsonObject("params").getAsJsonArray("diagnostics")[0].asJsonObject
        assertTrue(diagnostic.get("message").asString.startsWith("SolarShader implicit _LanguageDefine include:"))
        assertEquals(0, diagnostic.getAsJsonObject("range").getAsJsonObject("start").get("character").asInt)
        send(process, """{"id":21,"method":"textDocument/semanticTokens/full","params":{"textDocument":{"uri":"$uri"}}}""")
        server.reply("""{"id":21,"result":{"data":[0,0,8,1,0,1,0,8,1,0,1,7,4,2,0]}}""")
        assertEquals("[0,7,4,2,0]", receive(process.inputStream).getAsJsonObject("result").getAsJsonArray("data").toString())
        send(process, """{"id":22,"method":"textDocument/formatting","params":{"textDocument":{"uri":"$uri"},"options":{}}}""")
        val edit = JsonObject().apply {
            add("range", JsonParser.parseString("""{"start":{"line":1,"character":0},"end":{"line":3,"character":2}}"""))
            addProperty("newText", prefixes[1] + "struct Data {\n};")
        }
        server.reply("""{"id":22,"result":[$edit]}""")
        assertEquals("struct Data {\n};", receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject.get("newText").asString)
    }

    @Test
    fun emptyDefinitionListLeavesDocumentAndProtocolCoordinatesUnchanged() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, emptyList())
        open(process)
        assertEquals("struct Data {\n};", receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonObject("textDocument").get("text").asString)
        server.sent.reset()
        send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$uri"},"contentChanges":[{"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},"text":"\n"}]}}""")
        assertEquals(0, receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonArray("contentChanges")[0].asJsonObject.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        send(process, """{"id":23,"method":"textDocument/semanticTokens/full","params":{"textDocument":{"uri":"$uri"}}}""")
        server.reply("""{"id":23,"result":{"data":[0,7,4,2,0]}}""")
        assertEquals("[0,7,4,2,0]", receive(process.inputStream).getAsJsonObject("result").getAsJsonArray("data").toString())
    }

    @Test
    fun fragmentedUtf8MessagesAndIncrementalChangesKeepOriginalCoordinates() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        send(process, """{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"$uri","languageId":"slang","version":1,"text":"// 中文\nstruct Data {};"}}}""")
        val opened = receive(ByteArrayInputStream(server.sent.toByteArray()))
        val analyzed = opened.getAsJsonObject("params").getAsJsonObject("textDocument").get("text").asString
        assertTrue(analyzed.startsWith("#include \""))
        assertTrue(analyzed.endsWith("// 中文\nstruct Data {};"))
        server.sent.reset()
        send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$uri","version":2},"contentChanges":[{"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},"text":"\n"}]}}""")
        val changed = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonArray("contentChanges")[0].asJsonObject
        assertEquals(1, changed.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        server.sent.reset()
        send(process, """{"id":1,"method":"textDocument/definition","params":{"textDocument":{"uri":"$uri"},"position":{"line":2,"character":8}}}""")
        val request = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params")
        assertEquals(3, request.getAsJsonObject("position").get("line").asInt)
        server.reply("""{"id":1,"result":[{"uri":"file:///D:/project/Shader.material","range":{"start":{"line":3,"character":7},"end":{"line":3,"character":11}}}]}""")
        val target = receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject
        assertEquals(2, target.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        assertEquals(7, target.getAsJsonObject("range").getAsJsonObject("start").get("character").asInt)
    }

    @Test
    fun headerDoesNotIncludeItselfAndFullTextChangesKeepOnePrefix() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        send(process, """{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"${header.toUri()}","languageId":"slang","text":"struct Builtin {};"}}}""")
        assertEquals("struct Builtin {};", receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonObject("textDocument").get("text").asString)
        open(process)
        server.sent.reset()
        send(process, """{"method":"textDocument/didChange","params":{"textDocument":{"uri":"$uri"},"contentChanges":[{"text":"struct Updated {};"}]}}""")
        val text = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params").getAsJsonArray("contentChanges")[0].asJsonObject.get("text").asString
        assertEquals(1, text.lines().count { it.startsWith("#include") })
        assertTrue(text.endsWith("struct Updated {};"))
    }

    @Test
    fun diagnosticsAndDefinitionLinksRespectEachFilesCoordinates() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        open(process)
        server.reply("""{"method":"textDocument/publishDiagnostics","params":{"uri":"$uri","diagnostics":[{"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":4}},"message":"synthetic"},{"range":{"start":{"line":2,"character":3},"end":{"line":2,"character":4}},"message":"real","relatedInformation":[{"location":{"uri":"file:///d:/project/Other.slangh","range":{"start":{"line":5,"character":1},"end":{"line":5,"character":2}}},"message":"external"}]}]}}""")
        val diagnostics = receive(process.inputStream).getAsJsonObject("params").getAsJsonArray("diagnostics")
        assertEquals(2, diagnostics.size())
        assertTrue(diagnostics[0].asJsonObject.get("message").asString.startsWith("SolarShader implicit _LanguageDefine include:"))
        val diagnostic = diagnostics[1].asJsonObject
        assertEquals(1, diagnostic.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        val related = diagnostic.getAsJsonArray("relatedInformation")[0].asJsonObject.getAsJsonObject("location")
        assertEquals(5, related.getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        send(process, """{"id":2,"method":"textDocument/definition","params":{"textDocument":{"uri":"$uri"},"position":{"line":1,"character":3}}}""")
        val headerUri = header.toUri().toString()
        server.reply("""{"id":2,"result":[{"originSelectionRange":{"start":{"line":2,"character":1},"end":{"line":2,"character":3}},"targetUri":"$headerUri","targetRange":{"start":{"line":8,"character":0},"end":{"line":12,"character":2}},"targetSelectionRange":{"start":{"line":8,"character":7},"end":{"line":8,"character":11}}}]}""")
        val link = receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject
        assertEquals(headerUri, link.get("targetUri").asString)
        assertEquals(1, link.getAsJsonObject("originSelectionRange").getAsJsonObject("start").get("line").asInt)
        assertEquals(8, link.getAsJsonObject("targetSelectionRange").getAsJsonObject("start").get("line").asInt)
    }

    @Test
    fun semanticTokenDeltasExcludeInjectedLineWithoutMovingColumns() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        open(process)
        send(process, """{"id":3,"method":"textDocument/semanticTokens/full","params":{"textDocument":{"uri":"$uri"}}}""")
        server.reply("""{"id":3,"result":{"data":[0,0,8,1,0,1,4,3,2,0,0,5,2,3,0,2,1,4,2,0]}}""")
        val data = receive(process.inputStream).getAsJsonObject("result").getAsJsonArray("data")
        assertEquals("[0,4,3,2,0,0,5,2,3,0,2,1,4,2,0]", data.toString())
    }

    @Test
    fun completionResolveRestoresOpaqueDataAndMapsEditsOnlyOnce() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        open(process)
        send(process, """{"id":4,"method":"textDocument/completion","params":{"textDocument":{"uri":"$uri"},"position":{"line":0,"character":3}}}""")
        server.reply("""{"id":4,"result":[{"label":"ShaderStageAttribute","data":{"line":99,"character":7},"textEdit":{"range":{"start":{"line":1,"character":0},"end":{"line":1,"character":3}},"newText":"ShaderStageAttribute"}}]}""")
        val item = receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject
        assertEquals(0, item.getAsJsonObject("textEdit").getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        server.sent.reset()
        send(process, """{"id":5,"method":"completionItem/resolve","params":$item}""")
        val resolvedRequest = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params")
        assertEquals(99, resolvedRequest.getAsJsonObject("data").get("line").asInt)
        assertEquals(1, resolvedRequest.getAsJsonObject("textEdit").getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        server.reply("""{"id":5,"result":$resolvedRequest}""")
        val resolved = receive(process.inputStream).getAsJsonObject("result")
        assertEquals(0, resolved.getAsJsonObject("textEdit").getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
        server.sent.reset()
        send(process, """{"id":8,"method":"completionItem/resolve","params":$resolved}""")
        val repeated = receive(ByteArrayInputStream(server.sent.toByteArray())).getAsJsonObject("params")
        assertEquals(99, repeated.getAsJsonObject("data").get("line").asInt)
        assertEquals(1, repeated.getAsJsonObject("textEdit").getAsJsonObject("range").getAsJsonObject("start").get("line").asInt)
    }

    @Test
    fun formattingCannotInsertSyntheticIncludeIntoUserSource() {
        val server = WireProcess()
        val process = SolarShaderLspProcess(server, listOf(header))
        open(process)
        send(process, """{"id":6,"method":"textDocument/formatting","params":{"textDocument":{"uri":"$uri"},"options":{}}}""")
        val prefix = "#include \"${header.toString().replace('\\', '/')}\"\n"
        val edit = JsonObject().apply {
            add("range", JsonParser.parseString("""{"start":{"line":0,"character":0},"end":{"line":2,"character":2}}"""))
            addProperty("newText", prefix + "struct Data {\n};")
        }
        server.reply("""{"id":6,"result":[$edit]}""")
        val formatted = receive(process.inputStream).getAsJsonArray("result")[0].asJsonObject
        assertEquals("struct Data {\n};", formatted.get("newText").asString)
        assertFalse(formatted.get("newText").asString.contains("#include"))
        send(process, """{"id":7,"method":"textDocument/formatting","params":{"textDocument":{"uri":"$uri"},"options":{}}}""")
        edit.addProperty("newText", "#include \"wrong.slangh\"\nstruct Data {};\n")
        server.reply("""{"id":7,"result":[$edit]}""")
        assertTrue(receive(process.inputStream).has("error"))
    }

    private fun open(process: Process) {
        send(process, """{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"$uri","languageId":"slang","text":"struct Data {\n};"}}}""")
    }

    private fun send(process: Process, json: String) {
        val message = JsonParser.parseString(json).asJsonObject.apply { addProperty("jsonrpc", "2.0") }
        val body = message.toString().toByteArray(Charsets.UTF_8)
        val bytes = "Content-Length: ${body.size}\r\n\r\n".toByteArray(Charsets.US_ASCII) + body
        bytes.asList().chunked(7).forEach { process.outputStream.write(it.toByteArray()) }
        process.outputStream.flush()
    }

    private fun receive(input: InputStream): JsonObject {
        val header = StringBuilder()
        while (!header.endsWith("\r\n\r\n")) {
            val next = input.read()
            check(next >= 0)
            header.append(next.toChar())
        }
        val size = header.toString().substringAfter("Content-Length:").substringBefore('\r').trim().toInt()
        return JsonParser.parseString(input.readNBytes(size).toString(Charsets.UTF_8)).asJsonObject
    }

    private class WireProcess : Process() {
        val sent = ByteArrayOutputStream()
        private var received: InputStream = ByteArrayInputStream(ByteArray(0))

        fun reply(json: String) {
            val bytes = json.toByteArray(Charsets.UTF_8)
            received = ByteArrayInputStream("Content-Length: ${bytes.size}\r\n\r\n".toByteArray(Charsets.US_ASCII) + bytes)
        }

        override fun getInputStream() = received
        override fun getOutputStream(): OutputStream = sent
        override fun getErrorStream(): InputStream = ByteArrayInputStream(ByteArray(0))
        override fun waitFor() = 0
        override fun exitValue() = 0
        override fun destroy() {}
    }
}
