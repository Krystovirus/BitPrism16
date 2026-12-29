package com.bitprism16.dualscreen

import android.app.Presentation
import android.content.Context
import android.hardware.display.DisplayManager
import android.os.Bundle
import android.view.Display
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner

/**
 * Manages secondary OLED displays on dual-screen Android handhelds (Retroid Pocket Duo, AYN Thor).
 * CRITICAL: Applies FLAG_NOT_FOCUSABLE so touch interactions on the Companion screen NEVER steal
 * hardware gamepad focus away from the top GameActivity display!
 */
class DualScreenManager(
    private val activity: ComponentActivity,
    private val onDualScreenChanged: (Boolean) -> Unit
) {
    private val displayManager = activity.getSystemService(Context.DISPLAY_SERVICE) as DisplayManager
    private var presentation: CompanionPresentation? = null
    private var contentProvider: (@Composable () -> Unit)? = null

    private val displayListener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(displayId: Int) = attachIfAvailable()
        override fun onDisplayRemoved(displayId: Int) = detachIfGone(displayId)
        override fun onDisplayChanged(displayId: Int) {}
    }

    fun start(content: @Composable () -> Unit) {
        contentProvider = content
        displayManager.registerDisplayListener(displayListener, null)
        attachIfAvailable()
    }

    fun stop() {
        displayManager.unregisterDisplayListener(displayListener)
        dismiss()
    }

    fun isDualScreenActive(): Boolean = presentation != null

    private fun attachIfAvailable() {
        if (presentation != null) return
        val secondary = displayManager.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)
            .firstOrNull { it.displayId != Display.DEFAULT_DISPLAY }
            ?: displayManager.displays.firstOrNull { it.displayId != Display.DEFAULT_DISPLAY }
            ?: return

        val content = contentProvider ?: return
        runCatching {
            val pres = CompanionPresentation(activity, secondary, content)
            pres.show()
            presentation = pres
            onDualScreenChanged(true)
        }
    }

    private fun detachIfGone(displayId: Int) {
        if (presentation?.display?.displayId == displayId) {
            dismiss()
        }
    }

    private fun dismiss() {
        presentation?.dismiss()
        presentation = null
        onDualScreenChanged(false)
    }

    private class CompanionPresentation(
        private val hostActivity: ComponentActivity,
        display: Display,
        private val content: @Composable () -> Unit
    ) : Presentation(hostActivity, display) {

        override fun onCreate(savedInstanceState: Bundle?) {
            super.onCreate(savedInstanceState)
            window?.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE)
            window?.decorView?.let { decor ->
                decor.setViewTreeLifecycleOwner(hostActivity)
                decor.setViewTreeSavedStateRegistryOwner(hostActivity)
            }
            val composeView = ComposeView(context).apply {
                setViewTreeLifecycleOwner(hostActivity)
                setViewTreeSavedStateRegistryOwner(hostActivity)
                setContent(content)
            }
            setContentView(composeView)
        }
    }
}
