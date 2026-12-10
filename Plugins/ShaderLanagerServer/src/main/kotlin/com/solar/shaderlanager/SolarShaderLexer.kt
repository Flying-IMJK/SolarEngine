package com.solar.shaderlanager

import com.intellij.lexer.LexerBase
import com.intellij.psi.TokenType
import com.intellij.psi.tree.IElementType

object SolarShaderTokens {
    val IDENTIFIER = IElementType("IDENTIFIER", SolarShaderLanguage)
    val KEYWORD = IElementType("KEYWORD", SolarShaderLanguage)
    val NUMBER = IElementType("NUMBER", SolarShaderLanguage)
    val STRING = IElementType("STRING", SolarShaderLanguage)
    val LINE_COMMENT = IElementType("LINE_COMMENT", SolarShaderLanguage)
    val BLOCK_COMMENT = IElementType("BLOCK_COMMENT", SolarShaderLanguage)
    val PREPROCESSOR = IElementType("PREPROCESSOR", SolarShaderLanguage)
    val OPERATOR = IElementType("OPERATOR", SolarShaderLanguage)
    val LEFT_BRACE = IElementType("{", SolarShaderLanguage)
    val RIGHT_BRACE = IElementType("}", SolarShaderLanguage)
    val LEFT_PAREN = IElementType("(", SolarShaderLanguage)
    val RIGHT_PAREN = IElementType(")", SolarShaderLanguage)
    val LEFT_BRACKET = IElementType("[", SolarShaderLanguage)
    val RIGHT_BRACKET = IElementType("]", SolarShaderLanguage)
}

class SolarShaderLexer : LexerBase() {
    private var buffer: CharSequence = ""
    private var end = 0
    private var tokenStart = 0
    private var tokenEnd = 0
    private var tokenType: IElementType? = null

    override fun start(buffer: CharSequence, startOffset: Int, endOffset: Int, initialState: Int) {
        this.buffer = buffer
        end = endOffset
        tokenEnd = startOffset
        advance()
    }

    override fun getState() = 0
    override fun getTokenType() = tokenType
    override fun getTokenStart() = tokenStart
    override fun getTokenEnd() = tokenEnd
    override fun getBufferSequence() = buffer
    override fun getBufferEnd() = end

    override fun advance() {
        tokenStart = tokenEnd
        if (tokenStart == end) {
            tokenType = null
            return
        }

        val first = buffer[tokenEnd++]
        tokenType = when {
            first.isWhitespace() -> {
                while (tokenEnd < end && buffer[tokenEnd].isWhitespace()) tokenEnd++
                TokenType.WHITE_SPACE
            }
            first == '/' && tokenEnd < end && buffer[tokenEnd] == '/' -> {
                while (tokenEnd < end && buffer[tokenEnd] != '\n' && buffer[tokenEnd] != '\r') tokenEnd++
                SolarShaderTokens.LINE_COMMENT
            }
            first == '/' && tokenEnd < end && buffer[tokenEnd] == '*' -> {
                tokenEnd++
                var depth = 1
                while (tokenEnd < end && depth > 0) {
                    if (tokenEnd + 1 < end && buffer[tokenEnd] == '/' && buffer[tokenEnd + 1] == '*') {
                        depth++
                        tokenEnd += 2
                    } else if (tokenEnd + 1 < end && buffer[tokenEnd] == '*' && buffer[tokenEnd + 1] == '/') {
                        depth--
                        tokenEnd += 2
                    } else {
                        tokenEnd++
                    }
                }
                SolarShaderTokens.BLOCK_COMMENT
            }
            first == 'R' && tokenEnd < end && buffer[tokenEnd] == '"' -> {
                val delimiterStart = ++tokenEnd
                while (tokenEnd < end && buffer[tokenEnd] != '(' && buffer[tokenEnd] != '\n') tokenEnd++
                if (tokenEnd < end && buffer[tokenEnd] == '(') {
                    val closing = ")" + buffer.subSequence(delimiterStart, tokenEnd) + "\""
                    val closingStart = buffer.indexOf(closing, tokenEnd + 1)
                    tokenEnd = if (closingStart >= 0 && closingStart + closing.length <= end) {
                        closingStart + closing.length
                    } else {
                        end
                    }
                }
                SolarShaderTokens.STRING
            }
            first == '"' || first == '\'' -> {
                while (tokenEnd < end) {
                    val current = buffer[tokenEnd++]
                    if (current == '\\' && tokenEnd < end) tokenEnd++
                    else if (current == first || current == '\n' || current == '\r') break
                }
                SolarShaderTokens.STRING
            }
            first == '#' -> {
                while (tokenEnd < end && (buffer[tokenEnd].isLetter() || buffer[tokenEnd] == '_')) tokenEnd++
                SolarShaderTokens.PREPROCESSOR
            }
            first.isLetter() || first == '_' -> {
                while (tokenEnd < end && (buffer[tokenEnd].isLetterOrDigit() || buffer[tokenEnd] == '_')) tokenEnd++
                val word = buffer.subSequence(tokenStart, tokenEnd).toString()
                if (word in KEYWORDS || BUILTIN_TYPE.matches(word)) SolarShaderTokens.KEYWORD else SolarShaderTokens.IDENTIFIER
            }
            first.isDigit() || (first == '.' && tokenEnd < end && buffer[tokenEnd].isDigit()) -> {
                while (tokenEnd < end) {
                    val current = buffer[tokenEnd]
                    val previous = buffer[tokenEnd - 1]
                    if (current.isLetterOrDigit() || current == '.' || current == '_' ||
                        ((current == '+' || current == '-') && previous in "eEpP")) {
                        tokenEnd++
                    } else {
                        break
                    }
                }
                SolarShaderTokens.NUMBER
            }
            else -> when (first) {
                '{' -> SolarShaderTokens.LEFT_BRACE
                '}' -> SolarShaderTokens.RIGHT_BRACE
                '(' -> SolarShaderTokens.LEFT_PAREN
                ')' -> SolarShaderTokens.RIGHT_PAREN
                '[' -> SolarShaderTokens.LEFT_BRACKET
                ']' -> SolarShaderTokens.RIGHT_BRACKET
                else -> SolarShaderTokens.OPERATOR
            }
        }
    }

    companion object {
        private val BUILTIN_TYPE = Regex("(bool|int|uint|half|float|double)([1-4](x[1-4])?)?")
        private val KEYWORDS = setOf(
            "if", "else", "switch", "case", "default", "return", "while", "for", "do", "break", "continue",
            "discard", "let", "var", "const", "static", "void", "true", "false", "nullptr", "none",
            "in", "out", "inout", "ref", "uniform", "groupshared", "struct", "class", "interface", "enum",
            "public", "private", "internal", "protected", "export", "extern", "module", "import", "namespace",
            "using", "typedef", "typealias", "extension", "associatedtype", "this", "This", "get", "set",
            "property", "func", "where", "each", "expand", "typename", "is", "as", "sizeof", "alignof",
            "cbuffer", "tbuffer", "register", "packoffset", "row_major", "column_major", "nointerpolation",
            "globallycoherent", "snorm", "unorm", "no_diff", "fwd_diff", "bwd_diff", "spirv_asm",
            "dynamic_uniform", "defer", "try", "throw", "throws", "catch", "__init", "__subscript",
            "__generic", "__exported", "__include", "__target_switch", "__intrinsic_asm",
        )
    }
}
