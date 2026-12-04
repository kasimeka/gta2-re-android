-keepattributes SourceFile,LineNumberTable
-dontobfuscate

# JNI_OnLoad binds every slice's natives by class and method name, even natives Kotlin never calls.
-keepclasseswithmembers class com.gta2.android.** {
    native <methods>;
}

# Called only from native, looked up by name and signature.
-keepclassmembers class com.gta2.android.game.GameNative {
    static void runTasks();
    static void onEngineStarted(int);
    static void onScreenShown(int);
}
-keepclassmembers class com.gta2.android.controls.ControlsNative {
    static void onControlModeChanged(int);
}
-keepclassmembers class com.gta2.android.settings.SettingsNative {
    static void onOpenGameSettings();
}
-keepclassmembers class com.gta2.android.dualscreen.DualScreenNative {
    static void onHudContentChanged(float, float);
}
-keepclassmembers class com.gta2.android.mods.radar.map.PauseMapNative {
    static void onPauseMapShown(boolean);
}
# Swappy (port/third_party/swappy) builds it and calls these by name and signature.
-keep class com.gta2.android.framepacing.SwappyDisplayManager {
    <init>(long, android.app.Activity);
    void setPreferredDisplayModeId(int);
    void terminate();
}

-assumenosideeffects class kotlin.jvm.internal.Intrinsics {
    public static void checkNotNull(java.lang.Object);
    public static void checkNotNull(java.lang.Object, java.lang.String);
    public static void checkExpressionValueIsNotNull(java.lang.Object, java.lang.String);
    public static void checkNotNullExpressionValue(java.lang.Object, java.lang.String);
    public static void checkParameterIsNotNull(java.lang.Object, java.lang.String);
    public static void checkNotNullParameter(java.lang.Object, java.lang.String);
    public static void checkFieldIsNotNull(java.lang.Object, java.lang.String);
    public static void checkReturnedValueIsNotNull(java.lang.Object, java.lang.String);
}
