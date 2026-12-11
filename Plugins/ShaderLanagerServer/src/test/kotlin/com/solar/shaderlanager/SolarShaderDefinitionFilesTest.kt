package com.solar.shaderlanager

import org.junit.Test
import java.nio.file.Files
import java.nio.file.Path
import kotlin.test.assertEquals

class SolarShaderDefinitionFilesTest {
    @Test
    fun discoveryReadsDirectFilesSortsPreservesRootOrderAndDeduplicatesRealPaths() {
        val temporary = Files.createTempDirectory(Path.of(".tools").toAbsolutePath(), "definition-discovery-")
        try {
            val first = Files.createDirectories(temporary.resolve("First/Shaders/_LanguageDefine"))
            val nested = Files.createDirectories(first.resolve("Nested"))
            val second = Files.createDirectories(temporary.resolve("Second/Shaders/_LanguageDefine"))
            val z = Files.writeString(first.resolve("Z.slangh"), "")
            val a = Files.writeString(first.resolve("A.SLANGH"), "")
            val n = Files.writeString(nested.resolve("N.slangh"), "")
            val b = Files.writeString(second.resolve("B.slangh"), "")
            Files.writeString(first.resolve("Ignored.slang"), "")
            Files.writeString(first.parent.resolve("Outside.slangh"), "")
            assertEquals(listOf(b, a, z).map { it.toRealPath() },
                         findSolarShaderDefinitionFiles(listOf(second, first, first.resolve("."))))
            Files.delete(n)
            Files.writeString(nested.resolve("Added.slangh"), "")
            val added = Files.writeString(first.resolve("Added.slangh"), "")
            assertEquals(listOf(a, added, z).map { it.toRealPath() }, findSolarShaderDefinitionFiles(listOf(first)))
        } finally {
            Files.walk(temporary).use { paths -> paths.sorted(Comparator.reverseOrder()).forEach(Files::delete) }
        }
    }

    @Test
    fun missingAndEmptyDirectoriesHaveNoDefinitionFiles() {
        val temporary = Files.createTempDirectory(Path.of(".tools").toAbsolutePath(), "empty-definitions-")
        try {
            assertEquals(emptyList(), findSolarShaderDefinitionFiles(listOf(temporary, temporary.resolve("Missing"))))
        } finally {
            Files.delete(temporary)
        }
    }
}
