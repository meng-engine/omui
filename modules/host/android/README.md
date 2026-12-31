# omui.host.android

omui on Android (W10, G1): the framework draws every pixel (D-140) into the window the platform's `NativeActivity` gives it. An application is the shared library the platform loads; the package's Java (`android/java`) is what Java alone can answer.

![Example 01 on Android 7.0's emulator (720×1280, 320 dpi), its button tapped through the platform's input](media/hello-tapped.png)

`omui-devtools check android` (CI's android job) packs example 01's APK and checks what is inside; where the machine has KVM, it runs it on Android 7.0's emulator — it says it runs, a tap on its button changes the screen, Back ends it.

- **An application is `kind = "app"`.** On the desktop it links a program. On an Android row (`--target x86_64-linux-android`, `aarch64-linux-android`) it links the library the platform loads, and mcpp.plugins' `dist-apk` packs it into an APK signed with the published debug key: `mcpp run --target x86_64-linux-android --pkg-format apk` installs and runs it through `adb-run`, on the emulator or a phone. Example 01 is one such application.
- **The program's own `main` runs.** The platform calls `ANativeActivity_onCreate` (this host's). The host starts the program's `main`, found in the same library, on a thread of its own. `omui::run` there shows the application through `AndroidHost` (the SDK's `cfg(env = "android")` branch).
- **What the activity says, the runtime hears.**
  - The window appearing, changing size and going.
  - The display's density, which is the runtime's scale.
  - Pausing (frames stop) and resuming.
  - Touches, as touch pointers.
  - Keys, as keys, and the text each writes (the device's key map). Back is Escape: what is open closes, and when nothing changes the application goes to the background and keeps what it holds.
  - The platform conventions are Android's (`Platform::android`): a touch held asks for the context menu, and a scroll stops at its edge.
- **The soft keyboard** comes while the interface takes text (a text box, a terminal), and again at a tap in it. It writes into a view of the package's Java, so that what an input method composes (Chinese and others) is shown where the text is written and what it commits is written.
- **Over other applications** (`android_overlay`): a round while the activity is not seen, carried by a finger and left at a side; a tap brings the application back, a press held still draws a ring, from 0.2 s and full 0.8 s later, and opens a card. The card has a window of its own about the round, drawn by omui a frame at a time, so what moves in it moves as in the application's window; it goes once put away and at rest. Both are drawn and pressed by omui; Java keeps the windows. The person allows it in the system's settings (`android_allow_overlay`).
- **The network** (`android_on_network`): the name servers anew each time it changes.
- **The manifest.** The package adds its classes (`[package.metadata.dist-apk]`); a manifest of the application's own says `android:hasCode="true"`. It adds no permission: an application that shows something over others (`android_overlay`) declares `android.permission.SYSTEM_ALERT_WINDOW` in its own manifest.
- **The system's bars.** The interface is laid in what they and the keyboard leave, the ground drawn under them, and their icons dark on a light ground.
- **Frames.** Each frame is drawn on the CPU (`mrender::CpuRenderer`) and shown in the window (`ANativeWindow`, RGBA). The host waits for events and does not spin: it draws while something moves, sleeps until the next timer, and draws nothing while paused or without a window.
- **Why a package of its own.** It is built for Android alone and needs the NDK's libraries (`libandroid`, `liblog`); the NDK's headers appear in `src/native/activity.cpp` alone.

Not yet:
- the agent endpoint on the device (reached through `adb forward`);
- the GPU renderer;
- lifecycle state kept across the activity being recreated.
