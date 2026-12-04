package com.gta2.android.port.gamedataimport

import android.app.Activity
import android.app.AlertDialog
import android.widget.ScrollView
import com.gta2.android.R

/**
 * "Change game data", over the running game: imports a picked folder or a new download beside the game folder, then
 * offers [onRestart], after which the next start moves the import in (commitPendingImports).
 */
internal object GameDataSwapDialog {
    fun show(activity: Activity, picker: FolderPicker, onRestart: () -> Unit) {
        lateinit var dialog: AlertDialog
        val host =
            activityImportHost(activity, picker) {
                dialog.dismiss()
                confirmRestart(activity, onRestart)
            }
        val screen = GameDataImportScreen(activity, host, ImportMode.SWAP, importTargetIn(activity))
        val pad = (16 * activity.resources.displayMetrics.density).toInt()
        dialog =
            AlertDialog.Builder(activity)
                .setTitle(R.string.swap_title)
                .setView(
                    ScrollView(activity).apply {
                        setPadding(pad, 0, pad, 0)
                        addView(screen.body)
                    }
                )
                .setNegativeButton(R.string.swap_close, null)
                .setOnDismissListener { screen.cancel() }
                .show()
    }

    private fun confirmRestart(activity: Activity, onRestart: () -> Unit) {
        AlertDialog.Builder(activity)
            .setTitle(R.string.swap_ready_title)
            .setMessage(R.string.swap_ready_message)
            .setPositiveButton(R.string.swap_restart) { _, _ -> onRestart() }
            .setNegativeButton(R.string.swap_later, null)
            .show()
    }
}
