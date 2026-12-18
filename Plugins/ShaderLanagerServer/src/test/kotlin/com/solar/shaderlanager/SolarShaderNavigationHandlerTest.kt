package com.solar.shaderlanager

import com.intellij.openapi.util.TextRange
import org.junit.Test
import kotlin.test.assertEquals

class SolarShaderNavigationHandlerTest {
    @Test
    fun crossFileDefinitionsUseTheOnlyMatchingIdentifierOnTheReportedLine() {
        val text = "struct GBufferData\nGBufferSample SampleGBuffer(GBufferData data)\n#define SHADING_MODEL_WATER 4"
        val function = text.indexOf("GBufferSample")
        val macro = text.indexOf("#define")
        assertEquals(TextRange(7, 18), findSolarShaderDefinitionRange(text, 0, function - 1, "GBufferData", TextRange(2, 13)))
        assertEquals(TextRange(function + 14, function + 27),
                     findSolarShaderDefinitionRange(text, function, macro - 1, "SampleGBuffer", TextRange(function + 1, function + 14)))
        assertEquals(TextRange(macro + 8, macro + 27),
                     findSolarShaderDefinitionRange(text, macro, text.length, "SHADING_MODEL_WATER", TextRange(macro + 1, macro + 20)))
    }

    @Test
    fun ambiguousAndMissingIdentifiersKeepTheServerRange() {
        val text = "float Shade(float Shade)\nfloat ShadeExtra() { return 0; } // Shade\nfloat Shade()"
        val second = text.indexOf("float ShadeExtra")
        val third = text.indexOf("float Shade()")
        val original = TextRange(1, 6)
        assertEquals(original, findSolarShaderDefinitionRange(text, 0, second - 1, "Shade", original))
        val missing = TextRange(second + 1, second + 6)
        assertEquals(missing, findSolarShaderDefinitionRange(text, second, third - 1, "Shade", missing))
    }
}
