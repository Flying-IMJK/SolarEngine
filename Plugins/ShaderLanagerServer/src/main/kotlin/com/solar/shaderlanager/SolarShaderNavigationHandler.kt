package com.solar.shaderlanager

import com.intellij.codeInsight.navigation.actions.GotoDeclarationHandler
import com.intellij.openapi.editor.Editor
import com.intellij.openapi.fileEditor.OpenFileDescriptor
import com.intellij.openapi.util.TextRange
import com.intellij.platform.lsp.api.LspClientManager
import com.intellij.platform.lsp.api.LspServerState
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiDocumentManager
import com.intellij.psi.PsiFile
import com.intellij.psi.PsiManager
import com.intellij.psi.impl.FakePsiElement
import org.eclipse.lsp4j.DefinitionParams
import org.eclipse.lsp4j.Location
import org.eclipse.lsp4j.Position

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
        val definitions = client.sendRequestSync { it.textDocumentService.definition(params) } ?: return null
        val locations = definitions.map({ it }, { links -> links.map { Location(it.targetUri, it.targetSelectionRange) } })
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
            val range = TextRange(startOffset, endOffset)
            val name = targetDocument.getText(range).ifBlank { targetFile.name }
            DefinitionTarget(targetFile, range, name, "${targetFile.name}:${start.line + 1}:${start.character + 1}")
        }
        if (targets.isEmpty()) return null
        return targets.distinctBy { it.containingFile.virtualFile to it.textOffset }.toTypedArray()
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
