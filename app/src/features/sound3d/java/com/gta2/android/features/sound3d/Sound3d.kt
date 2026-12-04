package com.gta2.android.features.sound3d

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioFormat
import android.media.AudioManager
import android.media.Spatializer
import android.os.Build
import android.os.Handler
import android.os.Looper
import com.gta2.android.common.NativeLibrary

/** The 3D sound slice's facade: whether the system can spatialize the mix, and the output layout to mix in. */
internal object Sound3d {
    fun canSpatialize(context: Context): Boolean = Spatialization.canSpatialize(context)

    /** Calls [onChange] whenever [canSpatialize] may have changed, until the returned handle is closed. */
    fun track(context: Context, onChange: () -> Unit): AutoCloseable = Spatialization.track(context, onChange)

    /** Mix in 5.1 for the system to spatialize (true) or in stereo (false). Game thread. */
    fun setSpatialized(on: Boolean) = Sound3dNative.setSpatialized(on)
}

/** Bound by src/android/features/sound3d/sound3d_jni.cpp. */
private object Sound3dNative {
    init {
        NativeLibrary.load()
    }

    external fun setSpatialized(on: Boolean)
}

/**
 * Whether Android's Spatializer would render the game's 3D sound right now: available, switched on by the user, and
 * able to take 5.1 game audio on the current output (headphones that support it). The mixer then outputs 5.1 and the
 * system places it around the listener, with head tracking where the headphones have it; otherwise 3D sound is placed
 * in stereo.
 */
private object Spatialization {
    private val gameAudio =
        AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
            .build()

    private val surround =
        AudioFormat.Builder()
            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
            .setChannelMask(AudioFormat.CHANNEL_OUT_5POINT1)
            .setSampleRate(44100)
            .build()

    /** What the decision rests on, read from the system by [stateOf]. */
    data class State(
        val immersive: Boolean,
        val available: Boolean,
        val enabled: Boolean,
        val takesSurroundGameAudio: Boolean,
    )

    /** The decision itself: every condition must hold. */
    fun spatializes(state: State): Boolean =
        state.immersive && state.available && state.enabled && state.takesSurroundGameAudio

    /** Reads the Spatializer's state now; null before Android 12L or without one. */
    fun stateOf(context: Context): State? {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S_V2) return null
        val spatializer = context.getSystemService(AudioManager::class.java)?.spatializer ?: return null
        return State(
            immersive = spatializer.immersiveAudioLevel != Spatializer.SPATIALIZER_IMMERSIVE_LEVEL_NONE,
            available = spatializer.isAvailable,
            enabled = spatializer.isEnabled,
            takesSurroundGameAudio = spatializer.canBeSpatialized(gameAudio, surround),
        )
    }

    fun canSpatialize(context: Context): Boolean = stateOf(context)?.let(::spatializes) ?: false

    /**
     * Calls [onChange] whenever the answer may have changed: output devices or the Spatializer's own state; until the
     * returned handle is closed.
     */
    fun track(context: Context, onChange: () -> Unit): AutoCloseable {
        val audio = context.getSystemService(AudioManager::class.java) ?: return AutoCloseable {}
        val devices =
            object : AudioDeviceCallback() {
                override fun onAudioDevicesAdded(addedDevices: Array<out AudioDeviceInfo>?) = onChange()

                override fun onAudioDevicesRemoved(removedDevices: Array<out AudioDeviceInfo>?) = onChange()
            }
        audio.registerAudioDeviceCallback(devices, Handler(Looper.getMainLooper()))
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S_V2) {
            return AutoCloseable { audio.unregisterAudioDeviceCallback(devices) }
        }
        val spatializer = audio.spatializer
        val listener =
            object : Spatializer.OnSpatializerStateChangedListener {
                override fun onSpatializerEnabledChanged(spatializer: Spatializer, enabled: Boolean) = onChange()

                override fun onSpatializerAvailableChanged(spatializer: Spatializer, available: Boolean) = onChange()
            }
        spatializer.addOnSpatializerStateChangedListener(context.mainExecutor, listener)
        return AutoCloseable {
            spatializer.removeOnSpatializerStateChangedListener(listener)
            audio.unregisterAudioDeviceCallback(devices)
        }
    }
}
