package com.gta2.android.port.gamedataimport

import android.content.Intent
import android.net.Uri
import androidx.activity.ComponentActivity
import androidx.activity.result.contract.ActivityResultContracts

/** The system folder picker; create it while [activity] is being constructed (it registers for the result). */
internal class FolderPicker(private val activity: ComponentActivity) {
    private var onPicked: ((Uri) -> Unit)? = null

    private val launcher =
        activity.registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { treeUri ->
            val then = onPicked
            onPicked = null
            if (treeUri != null) {
                try {
                    activity.contentResolver.takePersistableUriPermission(
                        treeUri,
                        Intent.FLAG_GRANT_READ_URI_PERMISSION,
                    )
                } catch (_: SecurityException) {}
                then?.invoke(treeUri)
            }
        }

    /** Asks the player for a folder and hands it to [then] (only the latest request's [then]). */
    fun pick(then: (Uri) -> Unit) {
        onPicked = then
        launcher.launch(null)
    }
}
