package com.solar.shaderlanager

import com.intellij.lang.ASTNode
import com.intellij.lang.BracePair
import com.intellij.lang.Commenter
import com.intellij.lang.Language
import com.intellij.lang.PairedBraceMatcher
import com.intellij.lang.ParserDefinition
import com.intellij.lang.PsiParser
import com.intellij.openapi.fileTypes.LanguageFileType
import com.intellij.openapi.project.Project
import com.intellij.openapi.util.IconLoader
import com.intellij.psi.FileViewProvider
import com.intellij.psi.PsiFile
import com.intellij.psi.TokenType
import com.intellij.extapi.psi.ASTWrapperPsiElement
import com.intellij.psi.tree.IFileElementType
import com.intellij.psi.tree.TokenSet
import com.intellij.extapi.psi.PsiFileBase

object SolarShaderLanguage : Language("SolarShader")

object SolarShaderFileType : LanguageFileType(SolarShaderLanguage) {
    private val shaderIcon = IconLoader.getIcon("/icons/solarShader.svg", SolarShaderFileType::class.java)

    override fun getName() = "SolarShader"
    override fun getDescription() = "SolarShader shading language"
    override fun getDefaultExtension() = "slang"
    override fun getIcon() = shaderIcon
}

class SolarShaderParserDefinition : ParserDefinition {
    override fun createLexer(project: Project?) = SolarShaderLexer()

    override fun createParser(project: Project?) = PsiParser { root, builder ->
        val file = builder.mark()
        while (!builder.eof()) {
            builder.advanceLexer()
        }
        file.done(root)
        builder.treeBuilt
    }

    override fun getFileNodeType() = FILE
    override fun getWhitespaceTokens() = TokenSet.create(TokenType.WHITE_SPACE)
    override fun getCommentTokens() = TokenSet.create(SolarShaderTokens.LINE_COMMENT, SolarShaderTokens.BLOCK_COMMENT)
    override fun getStringLiteralElements() = TokenSet.create(SolarShaderTokens.STRING)
    override fun createElement(node: ASTNode) = ASTWrapperPsiElement(node)
    override fun createFile(viewProvider: FileViewProvider) = object : PsiFileBase(viewProvider, SolarShaderLanguage) {
        override fun getFileType() = SolarShaderFileType
    }

    companion object {
        private val FILE = IFileElementType(SolarShaderLanguage)
    }
}

class SolarShaderBraceMatcher : PairedBraceMatcher {
    override fun getPairs() = arrayOf(
        BracePair(SolarShaderTokens.LEFT_BRACE, SolarShaderTokens.RIGHT_BRACE, true),
        BracePair(SolarShaderTokens.LEFT_PAREN, SolarShaderTokens.RIGHT_PAREN, false),
        BracePair(SolarShaderTokens.LEFT_BRACKET, SolarShaderTokens.RIGHT_BRACKET, false),
    )

    override fun isPairedBracesAllowedBeforeType(lbraceType: com.intellij.psi.tree.IElementType,
                                               contextType: com.intellij.psi.tree.IElementType?) = true

    override fun getCodeConstructStart(file: PsiFile, openingBraceOffset: Int) = openingBraceOffset
}

class SolarShaderCommenter : Commenter {
    override fun getLineCommentPrefix() = "//"
    override fun getBlockCommentPrefix() = "/*"
    override fun getBlockCommentSuffix() = "*/"
    override fun getCommentedBlockCommentPrefix(): String? = null
    override fun getCommentedBlockCommentSuffix(): String? = null
}
