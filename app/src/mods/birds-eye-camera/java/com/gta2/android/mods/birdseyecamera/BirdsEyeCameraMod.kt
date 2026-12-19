package com.gta2.android.mods.birdseyecamera

import com.gta2.android.R
import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec

/** The bird's-eye camera's setting, its row on the Mods tab, and its use. */
internal object BirdsEyeCameraMod : ModSlice<CameraHeight> {
    override val default = CameraHeight.RISING
    override val codecs: List<PropertyCodec<CameraHeight, *>> =
        with(CodecsFor<CameraHeight>()) {
            listOf(bool("birdsEyeCamera", { it == CameraHeight.BIRDS_EYE }, { _, v -> CameraHeight.of(birdsEye = v) }))
        }

    override fun addRows(rows: ModRows, settings: CameraHeight, edit: ((CameraHeight) -> CameraHeight) -> Unit) {
        rows.addSwitch(
            R.string.mod_birds_eye_camera,
            R.string.mod_birds_eye_camera_summary,
            settings == CameraHeight.BIRDS_EYE,
        ) { birdsEye ->
            edit { CameraHeight.of(birdsEye) }
        }
    }

    override fun apply(settings: CameraHeight, game: GameSettings, budget: PowerBudget) =
        BirdsEyeCamera.setCameraHeight(settings)
}
