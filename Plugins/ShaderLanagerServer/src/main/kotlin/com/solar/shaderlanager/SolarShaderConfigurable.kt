package com.solar.shaderlanager

import com.intellij.openapi.components.service
import com.intellij.openapi.options.SearchableConfigurable
import com.intellij.openapi.project.Project
import com.intellij.openapi.ui.Messages
import com.intellij.ui.components.JBLabel
import com.intellij.util.ui.FormBuilder
import java.awt.BorderLayout
import java.io.IOException
import java.nio.file.FileAlreadyExistsException
import javax.swing.JButton
import javax.swing.JComponent
import javax.swing.JPanel

class SolarShaderConfigurable(private val project: Project) : SearchableConfigurable {
    override fun getId() = "com.solar.shaderlanager.settings"
    override fun getDisplayName() = "SolarShader"

    override fun createComponent(): JComponent {
        val settings = project.service<SolarShaderSettings>()
        val path = settings.configFile?.toString() ?: "Project directory unavailable"
        val generate = JButton("Generate configuration file")
        generate.isEnabled = settings.configFile != null && !project.isDefault
        generate.addActionListener {
            try {
                settings.generateConfiguration()
            } catch (error: FileAlreadyExistsException) {
                Messages.showInfoMessage(project, "The configuration file already exists and was not modified:\n$path", "SolarShader")
            } catch (error: IOException) {
                Messages.showErrorDialog(project, "Cannot generate the configuration file:\n${error.message}", "SolarShader")
            }
        }
        val configurationRow = JPanel(BorderLayout(8, 0))
        configurationRow.add(JBLabel(path), BorderLayout.CENTER)
        configurationRow.add(generate, BorderLayout.EAST)
        val form = FormBuilder.createFormBuilder()
            .addLabeledComponent("Configuration file:", configurationRow)
            .panel
        return JPanel(BorderLayout()).apply { add(form, BorderLayout.NORTH) }
    }

    override fun isModified() = false
    override fun apply() {}
}
