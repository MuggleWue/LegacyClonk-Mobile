package io.github.mugglewue.legacyclonk

import android.app.Activity
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.ColorSpace
import android.graphics.ImageDecoder
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import android.util.Log
import java.io.File
import java.io.IOException
import kotlin.concurrent.thread
import kotlin.math.max

/**
 * Lets the player choose a picture from the photo library, for C4ImagePicker.cpp.
 *
 * The system shows the library and hands over only the chosen picture, so no permission is needed. The picture is
 * turned upright, scaled down and stored as a PNG file, so the engine need not know the formats of photos.
 */
class PicturePicker(private val activity: Activity) {
    companion object {
        const val REQUEST_PICTURE = 7342
        private const val MAX_SIZE = 1024
        private const val CANCELED = ""
        private const val FAILED = "!"
    }

    // null while the player is choosing
    private var result: String? = null

    // Pictures of earlier requests are ignored.
    private var request = 0

    /** Called by the engine's thread. */
    fun start() {
        synchronized(this) {
            result = null
            ++request
        }
        activity.runOnUiThread {
            if (!open(photoPicker()) && !open(anyPicture())) finish(request, FAILED)
        }
    }

    /** Called by the engine's thread: path of the picture, or one of the constants above. */
    @Synchronized
    fun takeResult(): String? = result.also { result = null }

    private fun photoPicker(): Intent? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            Intent(MediaStore.ACTION_PICK_IMAGES).setType("image/*")
        } else {
            null
        }

    private fun anyPicture(): Intent =
        Intent(Intent.ACTION_GET_CONTENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE)

    @Suppress("DEPRECATION")
    private fun open(intent: Intent?): Boolean {
        if (intent == null) return false
        return try {
            activity.startActivityForResult(intent, REQUEST_PICTURE)
            true
        } catch (e: Exception) {
            Log.w("LegacyClonk", "Could not open the photo library", e)
            false
        }
    }

    @Synchronized
    private fun finish(forRequest: Int, value: String) {
        if (forRequest == request) result = value
    }

    fun onActivityResult(resultCode: Int, data: Intent?) {
        val current = synchronized(this) { request }
        val uri = data?.data
        if (resultCode != Activity.RESULT_OK || uri == null) {
            finish(current, CANCELED)
            return
        }
        // Pictures in a cloud are downloaded now, which takes a while.
        thread(name = "PicturePicker") {
            val value = try {
                val target = File(activity.cacheDir, "picture$current.png")
                target.outputStream().use { output ->
                    if (!load(uri).compress(Bitmap.CompressFormat.PNG, 100, output)) throw IOException("Could not store picture")
                }
                target.absolutePath
            } catch (e: Exception) {
                Log.e("LegacyClonk", "Could not load picture", e)
                FAILED
            } catch (e: OutOfMemoryError) {
                Log.e("LegacyClonk", "Picture is too large", e)
                FAILED
            }
            finish(current, value)
        }
    }

    private fun load(uri: Uri): Bitmap {
        return ImageDecoder.decodeBitmap(ImageDecoder.createSource(activity.contentResolver, uri)) { decoder, info, _ ->
            decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
            decoder.setTargetColorSpace(ColorSpace.get(ColorSpace.Named.SRGB))
            val size = max(info.size.width, info.size.height)
            if (size > MAX_SIZE) {
                decoder.setTargetSize(
                    max(1, info.size.width * MAX_SIZE / size),
                    max(1, info.size.height * MAX_SIZE / size)
                )
            }
        }
    }
}
