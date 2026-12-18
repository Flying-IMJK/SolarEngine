package com.solar.shaderlanager

import com.intellij.codeInsight.navigation.actions.GotoDeclarationHandler
import com.intellij.openapi.components.service
import com.intellij.openapi.editor.Editor
import com.intellij.openapi.fileEditor.OpenFileDescriptor
import com.intellij.openapi.util.TextRange
import com.intellij.platform.lsp.api.LspClient
import com.intellij.platform.lsp.api.LspClientManager
import com.intellij.platform.lsp.api.LspServerState
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiDocumentManager
import com.intellij.psi.PsiFile
import com.intellij.psi.PsiManager
import com.intellij.psi.impl.FakePsiElement
import com.intellij.psi.util.PsiTreeUtil
import org.eclipse.lsp4j.DefinitionParams
import org.eclipse.lsp4j.HoverParams
import org.eclipse.lsp4j.Location
import org.eclipse.lsp4j.Position
import java.nio.file.InvalidPathException
import java.nio.file.Path

internal fun findSolarShaderDefinitionRange(text: CharSequence, lineStart: Int, lineEnd: Int,
                                            name: String, reported: TextRange): TextRange {
    // Slang 2026.18 converts cross-file columns using the requesting document's UTF-16 boundaries.
    val lexer = SolarShaderLexer()
    lexer.start(text, lineStart, lineEnd, 0)
    var match: TextRange? = null
    while (lexer.tokenType != null) {
        if (lexer.tokenType == SolarShaderTokens.IDENTIFIER && lexer.tokenText == name) {
            if (match != null) return reported
            match = TextRange(lexer.tokenStart, lexer.tokenEnd)
        }
        lexer.advance()
    }
    return match ?: reported
}

class SolarShaderNavigationHandler : GotoDeclarationHandler {
    override fun getGotoDeclarationTargets(sourceElement: PsiElement?, offset: Int, editor: Editor): Array<PsiElement>? {
        val file = sourceElement?.containingFile ?: return null
        if (file.fileType != SolarShaderFileType) return null

        val document = editor.document
        val line = document.getLineNumber(offset)
        val client = LspClientManager.getInstance(file.project).getClients(SolarShaderLspIntegrationProvider::class.java)
            .firstOrNull { it.state == LspServerState.Running && it.descriptor.isSupportedFile(file.virtualFile) }
            ?: return null
        val params = DefinitionParams(client.getDocumentIdentifier(file.virtualFile),
                                      Position(line, offset - document.getLineStartOffset(line)))
        val definitions = client.sendRequestSync { it.textDocumentService.definition(params) }
        val locations = definitions?.map({ it }, { links -> links.map { Location(it.targetUri, it.targetSelectionRange) } })
        if (locations.isNullOrEmpty()) {
            val target = findAttributeTarget(sourceElement, client, params) ?: return null
            return arrayOf(target)
        }
        val targets = locations.mapNotNull { location ->
            val virtualFile = client.descriptor.findFileByUri(location.uri) ?: return@mapNotNull null
            val targetFile = PsiManager.getInstance(file.project).findFile(virtualFile) ?: return@mapNotNull null
            val targetDocument = PsiDocumentManager.getInstance(file.project).getDocument(targetFile) ?: return@mapNotNull null
            val start = location.range.start
            val end = location.range.end
            if (start.line !in 0 until targetDocument.lineCount || end.line !in 0 until targetDocument.lineCount) {
                return@mapNotNull null
            }
            val lineStart = targetDocument.getLineStartOffset(start.line)
            val lineEnd = targetDocument.getLineStartOffset(end.line)
            if (start.character !in 0..(targetDocument.getLineEndOffset(start.line) - lineStart) ||
                end.character !in 0..(targetDocument.getLineEndOffset(end.line) - lineEnd)) {
                return@mapNotNull null
            }
            val startOffset = lineStart + start.character
            val endOffset = lineEnd + end.character
            if (endOffset < startOffset) return@mapNotNull null
            var range = TextRange(startOffset, endOffset)
            if (virtualFile != file.virtualFile && virtualFile.fileType == SolarShaderFileType &&
                start.line == end.line && sourceElement.node.elementType == SolarShaderTokens.IDENTIFIER &&
                range.length == sourceElement.textLength) {
                range = findSolarShaderDefinitionRange(targetDocument.charsSequence, lineStart,
                                                       targetDocument.getLineEndOffset(start.line), sourceElement.text, range)
            }
            val name = targetDocument.getText(range).ifBlank { targetFile.name }
            DefinitionTarget(targetFile, range, name, "${targetFile.name}:${start.line + 1}:${range.startOffset - lineStart + 1}")
        }
        if (targets.isEmpty()) return null
        return targets.distinctBy { it.containingFile.virtualFile to it.textOffset }.toTypedArray()
    }

    private fun findAttributeTarget(source: PsiElement, client: LspClient, params: DefinitionParams): DefinitionTarget? {
        if (source.node.elementType != SolarShaderTokens.IDENTIFIER) return null
        val previous = PsiTreeUtil.skipWhitespacesAndCommentsBackward(source) ?: return null
        if (previous.text != "[" && previous.text != ",") return null

        // Slang 2026.18 reports user-defined attribute declarations only in hover markdown.
        val hoverParams = HoverParams(params.textDocument, params.position)
        val hover = client.sendRequestSync { it.textDocumentService.hover(hoverParams) } ?: return null
        val markdown = hover.contents?.right?.value ?: return null
        val name = source.text
        if (markdown.lineSequence().elementAtOrNull(1) != "attribute $name") return null
        val location = Regex("""Defined in (.+)\((\d+)\)""").matchEntire(markdown.trimEnd().substringAfterLast('\n'))
            ?: return null
        val basePath = source.project.basePath ?: return null
        val path = try {
            Path.of(basePath).resolve(location.groupValues[1]).normalize()
        } catch (_: InvalidPathException) {
            return null
        }
        val virtualFile = client.descriptor.findFileByUri(path.toUri().toString()) ?: return null
        if (virtualFile.fileType != SolarShaderFileType) return null
        val file = PsiManager.getInstance(source.project).findFile(virtualFile) ?: return null
        val document = PsiDocumentManager.getInstance(source.project).getDocument(file) ?: return null
        var line = (location.groupValues[2].toIntOrNull() ?: return null) - 1
        // The LSP bridge adjusts protocol positions, but the line in the markdown is plain text.
        val headers = source.project.service<SolarShaderSettings>().definitionFiles
        if (virtualFile == source.containingFile.virtualFile && path !in headers) {
            line -= headers.size
        }
        if (line !in 0 until document.lineCount) return null
        val start = document.getLineStartOffset(line)
        val end = document.getLineEndOffset(line)
        var token = file.findElementAt(start)
        while (token != null && token.textOffset < end) {
            if (token.node.elementType == SolarShaderTokens.IDENTIFIER &&
                (token.text == "${name}Attribute" || token.text == name) &&
                PsiTreeUtil.skipWhitespacesAndCommentsBackward(token)?.text == "struct") {
                return DefinitionTarget(file, token.textRange, token.text, "${file.name}:${line + 1}:${token.textOffset - start + 1}")
            }
            token = token.nextSibling
        }
        return null
    }

    private class DefinitionTarget(private val file: PsiFile, private val range: TextRange,
                                   private val label: String, private val location: String) : FakePsiElement() {
        override fun getParent() = file
        override fun getContainingFile() = file
        override fun getLanguage() = SolarShaderLanguage
        override fun getTextRange() = range
        override fun getTextOffset() = range.startOffset
        override fun getTextLength() = range.length
        override fun getName() = label
        override fun getLocationString() = location
        override fun isValid() = file.isValid
        override fun canNavigate() = file.virtualFile.isValid
        override fun canNavigateToSource() = canNavigate()

        override fun navigate(requestFocus: Boolean) {
            OpenFileDescriptor(file.project, file.virtualFile, range.startOffset).navigate(requestFocus)
        }
    }
}
