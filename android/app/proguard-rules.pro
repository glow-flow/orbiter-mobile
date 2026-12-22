# Keep SDL2 Android Java classes & JNI callbacks intact under R8
-keep class org.libsdl.app.** { *; }
-keep class com.orbiter.mobile.** { *; }
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}
-dontwarn org.libsdl.app.**
