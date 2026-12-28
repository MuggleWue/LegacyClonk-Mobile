package io.github.mugglewue.legacyclonk

import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.WindowInsets
import android.view.inputmethod.InputMethodManager
import android.widget.Toast
import org.libsdl.app.SDLActivity
import org.libsdl.app.SDLSurface
import java.io.File
import java.io.IOException
import kotlin.system.exitProcess

/**
 * LegacyClonk Android entry point.
 *
 * The game itself is native C++ (libmain.so, built from the CMakeLists.txt of the repository). This activity is
 * only the app around it: it tells the engine about the display and saves the log to a place the player chooses.
 * C4Mobile::PrepareFolders finds the folders, C4TouchGestures handles the touches.
 */
class MainActivity : SDLActivity() {
    private var pendingLogExport: File? = null
    private val picturePicker = PicturePicker(this)

    // Lets the search for games in the same Wi-Fi through. Held only while the game is visible.
    private var multicastLock: WifiManager.MulticastLock? = null

    companion object {
        private const val REQUEST_EXPORT_LOG = 7341

        private val LOG_FILENAME = Regex("Clonk(?:[0-9]+)?\\.log")
        private val EXPORT_FILENAME = Regex("Clonk(?:[0-9]+)?(?:-Network)?\\.log")
    }

    override fun getLibraries(): Array<String> = arrayOf("SDL2", "main")

    // Called by C4Mobile::UpdateDisplayScale: the two displays of a foldable device can differ
    fun getDisplayScale(): Float = resources.displayMetrics.densityDpi / 160f

    // Called by C4Mobile::UpdateDisplay: left, top, right, bottom in pixels
    fun getSafeInsets(): IntArray = safeInsets

    @Volatile
    private var safeInsets = IntArray(4)

    // Tells C4FullScreen to ask for the insets. The library is loaded while the activity is created, before its surface.
    private external fun onDisplayChanged()

    override fun createSDLSurface(context: Context): SDLSurface = GameSurface(context) {
        safeInsets = it
        onDisplayChanged()
    }

    /**
     * Called by C4Mobile::BeginTextInput. SDL asks for the keyboard only once, at the moment in which it creates the
     * view for the text. Some devices ignore that, so this asks again until the keyboard is there.
     */
    fun ensureKeyboard() = runOnUiThread {
        keyboardChecks.removeCallbacksAndMessages(null)
        for (delay in longArrayOf(400, 1000, 2000)) keyboardChecks.postDelayed(::askForKeyboard, delay)
    }

    private val keyboardChecks = Handler(Looper.getMainLooper())

    private fun askForKeyboard() {
        // SDL gives its view a size of 0 as soon as the text field is left.
        val view = currentFocus?.takeIf { it.width > 0 && it.onCheckIsTextEditor() } ?: return
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            keyboardChecks.removeCallbacksAndMessages(null)
            (getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager).showSoftInput(view, 0)
            return
        }
        if (view.rootWindowInsets?.isVisible(WindowInsets.Type.ime()) == true) {
            keyboardChecks.removeCallbacksAndMessages(null)
            return
        }
        Log.i("LegacyClonk", "The keyboard did not appear, asking again")
        (getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager).restartInput(view)
        view.windowInsetsController?.show(WindowInsets.Type.ime())
    }

    // Called by C4ImagePicker.cpp
    fun pickPicture() = picturePicker.start()
    fun pickedPicture(): String? = picturePicker.takeResult()

    fun setActiveLogPath(path: String) {
        try {
            val source = File(path).canonicalFile
            val userDir = File(filesDir, "user").canonicalFile
            if (source.parentFile == userDir && LOG_FILENAME.matches(source.name)) {
                CrashLog.setActiveFile(source)
            }
        } catch (_: Exception) {
        }
    }

    @Suppress("DEPRECATION")
    fun exportLogFile(path: String): Boolean {
        val source = File(path).canonicalFile
        val userDir = File(filesDir, "user").canonicalFile
        if (source.parentFile != userDir || !EXPORT_FILENAME.matches(source.name) || !source.isFile) {
            return false
        }
        val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
            type = "text/plain"
            putExtra(Intent.EXTRA_TITLE, source.name)
            addCategory(Intent.CATEGORY_OPENABLE)
        }
        return try {
            runOnUiThread {
                try {
                    pendingLogExport = source
                    startActivityForResult(intent, REQUEST_EXPORT_LOG)
                } catch (e: Exception) {
                    pendingLogExport = null
                    Log.e("LegacyClonk", "Could not open log export dialog", e)
                    Toast.makeText(this, R.string.log_export_error, Toast.LENGTH_LONG).show()
                }
            }
            true
        } catch (e: Exception) {
            Log.e("LegacyClonk", "Could not schedule log export", e)
            false
        }
    }

    @Suppress("DEPRECATION")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == PicturePicker.REQUEST_PICTURE) picturePicker.onActivityResult(resultCode, data)
        if (requestCode != REQUEST_EXPORT_LOG) return
        val source = pendingLogExport
        pendingLogExport = null
        if (resultCode != RESULT_OK || data?.data == null || source == null) return
        try {
            val output = contentResolver.openOutputStream(data.data!!, "w")
                ?: throw IOException("Could not open export target")
            source.inputStream().use { input ->
                output.use { destination -> input.copyTo(destination) }
            }
            Toast.makeText(this, R.string.log_export_success, Toast.LENGTH_LONG).show()
        } catch (e: Exception) {
            Log.e("LegacyClonk", "Could not export log", e)
            Toast.makeText(this, R.string.log_export_error, Toast.LENGTH_LONG).show()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        CrashLog.install(this)
        // StartActivity has done this, unless the system restores this activity directly.
        // It has to be finished before super.onCreate(), which starts the native thread.
        GameData.extract(this)
        super.onCreate(savedInstanceState)
        // The volume keys change the volume of the game even while nothing is playing
        volumeControlStream = AudioManager.STREAM_MUSIC
        multicastLock = (applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager)
            ?.createMulticastLock("LegacyClonk")
            ?.apply { setReferenceCounted(false) }
    }

    override fun onStart() {
        super.onStart()
        try {
            multicastLock?.acquire()
        } catch (e: RuntimeException) {
            // Games in the Wi-Fi may not be found, everything else works.
            Log.w("LegacyClonk", "Could not acquire multicast lock", e)
        }
    }

    override fun onStop() {
        multicastLock?.let { if (it.isHeld) it.release() }
        super.onStop()
    }

    override fun onDestroy() {
        super.onDestroy()
        // The engine cannot run twice in a process
        exitProcess(0)
    }
}
