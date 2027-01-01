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

    private var registered = false
    private var foreground = false
    private val displayListener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(displayId: Int) = reconcile()
        override fun onDisplayRemoved(displayId: Int) = reconcile()
        override fun onDisplayChanged(displayId: Int) = reconcile()
    }

    fun start(content: @Composable () -> Unit) {
        contentProvider = content
        if (foreground) resume()
    }

    fun resume() {
        foreground = true
        if (contentProvider == null) return
        if (!registered) {
            displayManager.registerDisplayListener(displayListener, null)
            registered = true
        }
        reconcile()
    }

    fun pause() {
        foreground = false
        if (registered) displayManager.unregisterDisplayListener(displayListener)
        registered = false
        dismiss()
    }

    fun stop() {
        contentProvider = null
        pause()
    }

    fun isDualScreenActive(): Boolean = presentation?.isShowing == true

    @Suppress("DEPRECATION")
    private fun reconcile() {
        val content = contentProvider ?: return
        if (!foreground || activity.isFinishing || activity.isDestroyed) return
        val primaryId = activity.windowManager.defaultDisplay.displayId
        val candidates = (displayManager.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).toList() +
            displayManager.displays.filter { it.displayId != Display.DEFAULT_DISPLAY })
            .distinctBy { it.displayId }
            .filter { it.displayId != primaryId && it.isValid && it.state != Display.STATE_OFF }
        val old = presentation
        if (old?.isShowing == true && candidates.any { it.displayId == old.display.displayId }) return
        dismiss()
        for (secondary in candidates) {
            val pres = CompanionPresentation(activity, secondary, content)
            try {
                pres.show()
            } catch (_: WindowManager.InvalidDisplayException) {
                continue
            } catch (_: WindowManager.BadTokenException) {
                continue
            } catch (_: SecurityException) {
                continue
            }
            presentation = pres
            pres.setOnDismissListener {
                if (presentation === pres) {
                    presentation = null
                    onDualScreenChanged(false)
                }
            }
            onDualScreenChanged(true)
            return
        }
    }

    private fun dismiss() {
        val old = presentation ?: return
        presentation = null
        old.dismiss()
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
