package com.gta2.android.gamedataimport

import android.content.Context
import android.util.Log
import android.widget.Toast
import com.gta2.android.R
import java.io.File
import java.io.IOException
import java.util.concurrent.atomic.AtomicBoolean

private const val TAG = "GTA2Import"

private fun dataDirsIn(dir: File): List<File> =
    dir.listFiles().orEmpty().filter { it.isDirectory && isDataDirName(it.name) }

/** Renames each pair's first file to its second, in order; on a failure undoes the renames done and throws. */
private fun renameAll(moves: List<Pair<File, File>>) {
    val done = moves.takeWhile { (from, to) -> from.renameTo(to) }
    if (done.size < moves.size) {
        done.asReversed().forEach { (from, to) -> to.renameTo(from) }
        val (from, to) = moves[done.size]
        throw IOException("could not move $from to $to")
    }
}

/**
 * Replaces the game folder's data with the complete import in [ImportDirs.ready], all or nothing. Everything else in
 * the game folder (the saves in player/) stays. Only while nothing reads the game data.
 */
internal fun commitReadyImport(dirs: ImportDirs): Result<Unit> = runCatching {
    dirs.trash.deleteRecursively()
    check(dirs.trash.mkdirs()) { "could not create ${dirs.trash}" }
    check(dirs.target.isDirectory || dirs.target.mkdirs()) { "could not create ${dirs.target}" }
    val incoming = dataDirsIn(dirs.ready).map { it to File(dirs.target, it.name) }
    check(incoming.isNotEmpty()) { "the import holds no data folder" }
    val outgoing = dataDirsIn(dirs.target).map { it to File(dirs.trash, it.name) }
    renameAll(outgoing + incoming + (dirs.ready to File(dirs.trash, dirs.ready.name)))
    dirs.trash.deleteRecursively()
}

// Set once the process's first activity looked for waiting imports; a recreated activity may sit over a running game.
private val pendingChecked = AtomicBoolean(false)

/**
 * Moves in each complete import that waits beside a game folder ([ImportMode.SWAP]), once per process, before the
 * game first starts; a failure keeps the data in use, drops the import and tells the player.
 */
fun commitPendingImports(context: Context) {
    if (pendingChecked.getAndSet(true)) return
    gameDirsIn(context)
        .map(::ImportDirs)
        .filter { it.ready.isDirectory }
        .mapNotNull { dirs -> commitReadyImport(dirs).exceptionOrNull()?.also { dirs.ready.deleteRecursively() } }
        .forEach { e ->
            Log.e(TAG, "could not replace the game data", e)
            val text = context.getString(R.string.swap_commit_failed, e.message.orEmpty())
            Toast.makeText(context, text, Toast.LENGTH_LONG).show()
        }
}
