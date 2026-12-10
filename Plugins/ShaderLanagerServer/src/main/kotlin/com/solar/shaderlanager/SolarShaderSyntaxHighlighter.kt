package com.solar.shaderlanager

import com.intellij.openapi.editor.DefaultLanguageHighlighterColors
import com.intellij.openapi.editor.colors.TextAttributesKey
import com.intellij.openapi.fileTypes.SyntaxHighlighterBase
import com.intellij.openapi.fileTypes.SyntaxHighlighterFactory
import com.intellij.openapi.project.Project
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.psi.tree.IElementType

class SolarShaderSyntaxHighlighterFactory : SyntaxHighlighterFactory() {
    override fun getSyntaxHighlighter(project: Project?, virtualFile: VirtualFile?) = SolarShaderSyntaxHighlighter()
}

class SolarShaderSyntaxHighlighter : SyntaxHighlighterBase() {
    override fun getHighlightingLexer() = SolarShaderLexer()

    override fun getTokenHighlights(tokenType: IElementType): Array<TextAttributesKey> = pack(when (tokenType) {
        SolarShaderTokens.KEYWORD -> DefaultLanguageHighlighterColors.KEYWORD
        SolarShaderTokens.NUMBER -> DefaultLanguageHighlighterColors.NUMBER
        SolarShaderTokens.STRING -> DefaultLanguageHighlighterColors.STRING
        SolarShaderTokens.LINE_COMMENT -> DefaultLanguageHighlighterColors.LINE_COMMENT
        SolarShaderTokens.BLOCK_COMMENT -> DefaultLanguageHighlighterColors.BLOCK_COMMENT
        SolarShaderTokens.PREPROCESSOR -> DefaultLanguageHighlighterColors.METADATA
        SolarShaderTokens.LEFT_BRACE, SolarShaderTokens.RIGHT_BRACE -> DefaultLanguageHighlighterColors.BRACES
        SolarShaderTokens.LEFT_PAREN, SolarShaderTokens.RIGHT_PAREN -> DefaultLanguageHighlighterColors.PARENTHESES
        SolarShaderTokens.LEFT_BRACKET, SolarShaderTokens.RIGHT_BRACKET -> DefaultLanguageHighlighterColors.BRACKETS
        SolarShaderTokens.OPERATOR -> DefaultLanguageHighlighterColors.OPERATION_SIGN
        else -> null
    })
}
