package io.github.mugglewue.legacyclonk

import android.content.Context
import android.os.Build
import android.view.SurfaceHolder
import android.view.View
import android.view.WindowInsets
import org.libsdl.app.SDLSurface

/** Tells the engine which edges of the screen are covered: left, top, right, bottom in pixels. */
class GameSurface(context: Context, private val onInsets: (IntArray) -> Unit) : SDLSurface(context) {
    private var known: IntArray? = null

    init {
        setOnApplyWindowInsetsListener { _: View, insets: WindowInsets ->
            val covered = getCovered(insets)
            if (!covered.contentEquals(known)) {
                known = covered
                onInsets(covered)
            }
            insets
        }
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        super.surfaceChanged(holder, format, width, height)
        // After turning or folding, the camera is elsewhere.
        requestApplyInsets()
    }

    // Only cameras and visible system bars. Menus may lie where the system listens for swipes.
    private fun getCovered(insets: WindowInsets): IntArray {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            // The keyboard brings the navigation bar along. A new layout would take the text field away from it.
            if (insets.isVisible(WindowInsets.Type.ime())) known?.let { return it }
            val covered = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
            return intArrayOf(covered.left, covered.top, covered.right, covered.bottom)
        }
        val cutout = insets.displayCutout ?: return IntArray(4)
        return intArrayOf(cutout.safeInsetLeft, cutout.safeInsetTop, cutout.safeInsetRight, cutout.safeInsetBottom)
    }
}
