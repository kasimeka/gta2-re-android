package com.gta2.android.mods.reg2multiplayer

/** The chat's natives: what a chat key's press types, and the chat lines showing now. */
internal object Reg2ChatNative {
    /** Before a chat key's press: the character it types, for the server's copy of the line. */
    external fun noteTyped(dik: Int, ch: Int)

    /** The chat lines still showing, the oldest first, one a line ("" for none). */
    external fun chatText(): String
}
