package com.bitprism16.dualscreen

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.View
import com.bitprism16.bridge.NativeEngine

/** The only source for handheld companion imagery is gba-duo's own second framebuffer. */
class DuoFrameView(context: Context) : View(context) {
    private var generation = -1L
    private var bitmap: Bitmap? = null
    private val dst = RectF()
    private val pixels = Paint().apply { isFilterBitmap = false }
    private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.LTGRAY
        textAlign = Paint.Align.CENTER
        textSize = android.util.TypedValue.applyDimension(
            android.util.TypedValue.COMPLEX_UNIT_SP, 14f, resources.displayMetrics
        )
    }
    private val poll = object : Runnable {
        override fun run() {
            if (!isAttachedToWindow || windowVisibility != VISIBLE) return
            val frame = NativeEngine.nativeCopySecondaryFrame(generation)
            if (frame != null && frame.size >= 3) {
                generation = frame[0].toLong() and 0xffffffffL
                val w = frame[1]
                val h = frame[2]
                if (w in 1..2048 && h in 1..2048 && w.toLong() * h == frame.size - 3L) {
                    var b = bitmap
                    if (b == null || b.width != w || b.height != h) {
                        b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                        bitmap = b
                    }
                    b.setPixels(frame, 3, w, 0, 0, w, h)
                } else bitmap = null
                invalidate()
            }
            postOnAnimationDelayed(this, 16L)
        }
    }

    override fun onAttachedToWindow() {
        super.onAttachedToWindow()
        generation = -1L
        removeCallbacks(poll)
        postOnAnimation(poll)
    }

    override fun onWindowVisibilityChanged(visibility: Int) {
        super.onWindowVisibilityChanged(visibility)
        removeCallbacks(poll)
        if (visibility == VISIBLE && isAttachedToWindow) postOnAnimation(poll)
    }

    override fun onDetachedFromWindow() {
        removeCallbacks(poll)
        bitmap = null
        super.onDetachedFromWindow()
    }

    override fun onDraw(canvas: Canvas) {
        canvas.drawColor(Color.BLACK)
        val b = bitmap
        if (b == null) {
            canvas.drawText("gba-duo: нет второго кадра", width / 2f, height / 2f, label)
            return
        }
        val scale = minOf(width.toFloat() / b.width, height.toFloat() / b.height)
        val x = (width - b.width * scale) / 2f
        val y = (height - b.height * scale) / 2f
        dst.set(x, y, width - x, height - y)
        canvas.drawBitmap(b, null, dst, pixels)
    }
}
