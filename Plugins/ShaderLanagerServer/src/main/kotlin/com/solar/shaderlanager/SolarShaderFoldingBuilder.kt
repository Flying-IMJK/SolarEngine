package com.solar.shaderlanager

import com.intellij.lang.ASTNode
import com.intellij.lang.folding.FoldingBuilderEx
import com.intellij.lang.folding.FoldingDescriptor
import com.intellij.openapi.editor.Document
import com.intellij.openapi.progress.ProgressManager
import com.intellij.openapi.project.DumbAware
import com.intellij.openapi.util.TextRange
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiFile

class SolarShaderFoldingBuilder : FoldingBuilderEx(), DumbAware {
    override fun buildFoldRegions(root: PsiElement, document: Document, quick: Boolean): Array<FoldingDescriptor> {
        val file = root as? PsiFile ?: return emptyArray()
        if (file.fileType != SolarShaderFileType) return emptyArray()

        val lexer = SolarShaderLexer()
        lexer.start(document.charsSequence)
        val openings = ArrayDeque<Int>()
        val regions = mutableListOf<FoldingDescriptor>()
        while (lexer.tokenType != null) {
            ProgressManager.checkCanceled()
            when (lexer.tokenType) {
                SolarShaderTokens.LEFT_BRACE -> openings.addLast(lexer.tokenStart)
                SolarShaderTokens.RIGHT_BRACE -> if (openings.isNotEmpty()) {
                    val start = openings.removeLast()
                    if (document.getLineNumber(start) < document.getLineNumber(lexer.tokenStart)) {
                        regions.add(FoldingDescriptor(file.node, TextRange(start, lexer.tokenEnd)))
                    }
                }
            }
            lexer.advance()
        }
        return regions.toTypedArray()
    }

    override fun getPlaceholderText(node: ASTNode) = "{...}"
    override fun isCollapsedByDefault(node: ASTNode) = false
}
