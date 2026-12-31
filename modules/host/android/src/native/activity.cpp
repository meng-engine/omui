// The platform's NativeActivity for omui.host.android:native: the NDK's
// headers here and nowhere else. The activity's callbacks run on the
// platform's thread; they hand what happened to the program's thread, which
// runs the program's own `main` (the host's loop is in it) — found in this
// library by name, as the platform finds ANativeActivity_onCreate. The input
// queue is read on the platform's thread (its looper), its events handed over
// the same way. The window is the program's to draw in until the platform
// takes it back, which waits until a frame being shown is done.
module;
#include <android/asset_manager.h>
#include <android/choreographer.h>
#include <android/configuration.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <jni.h>
module omui.host.android;

import std;
import mcpplibs.os;
import mlibs.utf8;
import :native;

namespace omui::android::native {

namespace {

constexpr int input_ident = 1;

ANativeActivity*        activity = nullptr;
std::mutex              handed;          // what is handed over: pending, woken
std::condition_variable arrived;
std::deque<Event>       pending;
bool                    woken = false;
std::mutex              window_guard;    // the window, while a frame is shown in it
ANativeWindow*          window = nullptr;
int                     geometry_width = 0, geometry_height = 0;
std::atomic<float>      density{1.0f};
AInputQueue*            queue = nullptr;
std::atomic<bool>       program_running{false};
ARect                   content{};        // what the system's bars and keyboard leave (under window_guard)
AChoreographer*         choreographer = nullptr;  // the platform thread's: what the program asks of it is posted there

constexpr char show_keyboard = 'K', hide_keyboard = 'k', light_bars = 'L', dark_bars = 'D', to_back = 'B';

void hand(Event event) {
    {
        const std::scoped_lock lock(handed);
        pending.push_back(event);
    }
    arrived.notify_all();
}

void read_density() {
    if (!activity) return;
    AConfiguration* config = AConfiguration_new();
    AConfiguration_fromAssetManager(config, activity->assetManager);
    const std::int32_t dpi = AConfiguration_getDensity(config);
    AConfiguration_delete(config);
    // 0 (ACONFIGURATION_DENSITY_DEFAULT) and "any": the baseline, 160 dpi.
    density.store(dpi > 0 && dpi < 0xfffe ? static_cast<float>(dpi) / 160.0f : 1.0f);
}

// A touch's event: each pointer it names, as the platform numbers them.
void touched(const AInputEvent* event) {
    const std::int32_t action = AMotionEvent_getAction(event);
    const std::int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    const auto index = static_cast<std::size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const auto pointer_event = [&](Event::Kind kind, std::size_t at) {
        hand({.kind = kind, .pointer = AMotionEvent_getPointerId(event, at), .x = AMotionEvent_getX(event, at), .y = AMotionEvent_getY(event, at)});
    };
    switch (masked) {
        case AMOTION_EVENT_ACTION_DOWN: pointer_event(Event::Kind::touch_down, 0); break;
        case AMOTION_EVENT_ACTION_POINTER_DOWN: pointer_event(Event::Kind::touch_down, index); break;
        case AMOTION_EVENT_ACTION_UP: pointer_event(Event::Kind::touch_up, 0); break;
        case AMOTION_EVENT_ACTION_POINTER_UP: pointer_event(Event::Kind::touch_up, index); break;
        case AMOTION_EVENT_ACTION_CANCEL:
            for (std::size_t at = 0; at < AMotionEvent_getPointerCount(event); ++at) pointer_event(Event::Kind::touch_cancel, at);
            break;
        case AMOTION_EVENT_ACTION_MOVE:
            for (std::size_t at = 0; at < AMotionEvent_getPointerCount(event); ++at) pointer_event(Event::Kind::touch_move, at);
            break;
        default: break;
    }
}

// A key that is the system's to answer whichever application is in front.
bool systems(std::int32_t key) noexcept {
    switch (key) {
        case AKEYCODE_HOME:
        case AKEYCODE_CALL:
        case AKEYCODE_ENDCALL:
        case AKEYCODE_VOLUME_UP:
        case AKEYCODE_VOLUME_DOWN:
        case AKEYCODE_VOLUME_MUTE:
        case AKEYCODE_MUTE:
        case AKEYCODE_POWER:
        case AKEYCODE_CAMERA:
        case AKEYCODE_HEADSETHOOK:
        case AKEYCODE_APP_SWITCH:
        case AKEYCODE_ASSIST:
        case AKEYCODE_BRIGHTNESS_DOWN:
        case AKEYCODE_BRIGHTNESS_UP: return true;
        default: return key >= AKEYCODE_MEDIA_PLAY_PAUSE && key <= AKEYCODE_MEDIA_FAST_FORWARD;
    }
}

// What a key writes, by the key map of the device that sent it (a soft keyboard's keys come from the virtual one):
// on the platform's thread. 0: nothing — a control, a dead key, or a key of no character.
std::uint32_t written_by(std::int32_t device, std::int32_t key, std::int32_t meta) {
    if (!activity || !activity->env) return 0;
    JNIEnv* env = activity->env;
    const auto failed = [&] {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    };
    static jclass    maps = nullptr;
    static jmethodID load = nullptr, get = nullptr;
    static jobject   map = nullptr;
    static std::int32_t of = 0;
    if (!maps) {
        jclass found = env->FindClass("android/view/KeyCharacterMap");
        if (failed() || !found) return 0;
        maps = static_cast<jclass>(env->NewGlobalRef(found));
        env->DeleteLocalRef(found);
        load = env->GetStaticMethodID(maps, "load", "(I)Landroid/view/KeyCharacterMap;");
        get = env->GetMethodID(maps, "get", "(II)I");
    }
    if (!map || of != device) {
        if (map) env->DeleteGlobalRef(map), map = nullptr;
        jobject loaded = env->CallStaticObjectMethod(maps, load, device);
        if (failed() || !loaded) return 0;
        map = env->NewGlobalRef(loaded);
        env->DeleteLocalRef(loaded);
        of = device;
    }
    const jint value = env->CallIntMethod(map, get, key, meta);
    if (failed() || value < 0x20 || value == 0x7f) return 0;  // a dead key's accent is negative
    return static_cast<std::uint32_t>(value);
}

// The soft keyboard shown or hidden, on the platform's thread. It is asked for the window's own view: the input method
// serves that one, and not the activity's content view, which holds no focus — ANativeActivity_showSoftInput asks for
// that one, and the request is dropped.
void keyboard_of_window(bool shown) {
    JNIEnv* env = activity->env;
    if (env->PushLocalFrame(16) != 0) return;
    const auto call = [env](jobject on, const char* name, const char* signature, auto... with) -> jobject {
        if (!on || env->ExceptionCheck()) return nullptr;
        jmethodID method = env->GetMethodID(env->GetObjectClass(on), name, signature);
        return method ? env->CallObjectMethod(on, method, with...) : nullptr;
    };
    jobject window_of = call(activity->clazz, "getWindow", "()Landroid/view/Window;");
    jobject view = call(window_of, "getDecorView", "()Landroid/view/View;");
    jobject manager = call(activity->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", env->NewStringUTF("input_method"));
    if (view && manager && !env->ExceptionCheck()) {
        jclass managers = env->GetObjectClass(manager);
        if (shown) {
            env->CallBooleanMethod(manager, env->GetMethodID(managers, "showSoftInput", "(Landroid/view/View;I)Z"), view, 0);
        } else {
            jobject token = call(view, "getWindowToken", "()Landroid/os/IBinder;");
            if (token) env->CallBooleanMethod(manager, env->GetMethodID(managers, "hideSoftInputFromWindow", "(Landroid/os/IBinder;I)Z"), token, 0);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

// The task put behind what was there before it, the activity and its program kept. Where the system does not allow
// that, the activity ends.
void leave_the_screen() {
    JNIEnv* env = activity->env;
    jmethodID move = env->GetMethodID(env->GetObjectClass(activity->clazz), "moveTaskToBack", "(Z)Z");
    const bool moved = move && env->CallBooleanMethod(activity->clazz, move, JNI_TRUE) == JNI_TRUE;
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (!moved) ANativeActivity_finish(activity);
}

// What the program asked, done on the platform's thread.
void obey(long, void* asked) {
    const char what = static_cast<char>(reinterpret_cast<std::uintptr_t>(asked));
    // (A looper's callback, no Java call under it: local references are let go here, not by a return.)
    if (!activity || activity->env->PushLocalFrame(16) != 0) return;
    JNIEnv* const env = activity->env;
    switch (what) {
        case show_keyboard: keyboard_of_window(true); break;
        case hide_keyboard: keyboard_of_window(false); break;
        case to_back: leave_the_screen(); break;
        default: {
            jobject window_of = env->CallObjectMethod(activity->clazz, env->GetMethodID(env->GetObjectClass(activity->clazz), "getWindow", "()Landroid/view/Window;"));
            jobject view = window_of ? env->CallObjectMethod(window_of, env->GetMethodID(env->GetObjectClass(window_of), "getDecorView", "()Landroid/view/View;")) : nullptr;
            constexpr jint light_status = 0x2000, light_navigation = 0x10;  // View.SYSTEM_UI_FLAG_LIGHT_*
            if (view) env->CallVoidMethod(view, env->GetMethodID(env->GetObjectClass(view), "setSystemUiVisibility", "(I)V"), what == light_bars ? light_status | light_navigation : 0);
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    env->PopLocalFrame(nullptr);
}

// From any thread: the callback runs on the platform's, at its next frame.
void ask(char what) {
    if (choreographer) AChoreographer_postFrameCallback(choreographer, obey, reinterpret_cast<void*>(static_cast<std::uintptr_t>(what)));
}

// The input queue's events, on the platform's thread: each handed over, each finished.
int read_input(int, int, void*) {
    AInputEvent* event = nullptr;
    while (queue && AInputQueue_getEvent(queue, &event) >= 0) {
        if (AInputQueue_preDispatchEvent(queue, event)) continue;  // the platform's own (an IME's)
        int handled = 0;
        if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
            touched(event);
            handled = 1;
        } else if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
            const std::int32_t action = AKeyEvent_getAction(event);
            if (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) {
                // The system's own — the volume, the call, what plays — stay the system's.
                handled = systems(AKeyEvent_getKeyCode(event)) ? 0 : 1;
                if (handled) {
                    const std::int32_t meta = AKeyEvent_getMetaState(event);
                    const bool         chord = (meta & (AMETA_CTRL_ON | AMETA_ALT_ON | AMETA_META_ON)) != 0;
                    hand({.kind = action == AKEY_EVENT_ACTION_DOWN ? Event::Kind::key_down : Event::Kind::key_up, .key = AKeyEvent_getKeyCode(event),
                          .meta = static_cast<std::uint32_t>(meta),
                          .written = action == AKEY_EVENT_ACTION_DOWN && !chord ? written_by(AInputEvent_getDeviceId(event), AKeyEvent_getKeyCode(event), meta) : 0});
                }
                // (Back is the program's to answer: it closes what is open, else ends the activity.)
            }
        }
        AInputQueue_finishEvent(queue, event, handled);
    }
    return 1;
}

void on_window_created(ANativeActivity*, ANativeWindow* made) {
    {
        const std::scoped_lock lock(window_guard);
        window = made;
        geometry_width = geometry_height = 0;
    }
    hand({.kind = Event::Kind::window});
}

void on_window_destroyed(ANativeActivity*, ANativeWindow*) {
    {
        const std::scoped_lock lock(window_guard);  // a frame being shown is done first
        window = nullptr;
    }
    hand({.kind = Event::Kind::no_window});
}

void on_window_resized(ANativeActivity*, ANativeWindow*) { hand({.kind = Event::Kind::resized}); }

void on_content_changed(ANativeActivity*, const ARect* rect) {
    {
        const std::scoped_lock lock(window_guard);
        content = *rect;
    }
    hand({.kind = Event::Kind::resized});
}

void on_input_created(ANativeActivity*, AInputQueue* made) {
    queue = made;
    AInputQueue_attachLooper(queue, ALooper_forThread(), input_ident, read_input, nullptr);
}

void on_input_destroyed(ANativeActivity*, AInputQueue* gone) {
    AInputQueue_detachLooper(gone);
    if (queue == gone) queue = nullptr;
}

void on_configuration_changed(ANativeActivity*) {
    read_density();
    hand({.kind = Event::Kind::resized});
}

// ── the package's Java (omui/host): what only Java can answer ──

jclass host_class = nullptr;  // org.omui.host.Host, by the application's class loader; none: a package without it

std::string text_of(JNIEnv* env, jstring string) {
    if (!string) return {};
    // (UTF-16 as Java holds it: a character beyond the basic plane stays one.)
    const jchar* units = env->GetStringChars(string, nullptr);
    std::string out;
    if (units) {
        const jsize length = env->GetStringLength(string);
        for (jsize i = 0; i < length; ++i) {
            char32_t one = units[i];
            if (one >= 0xd800 && one < 0xdc00 && i + 1 < length && units[i + 1] >= 0xdc00 && units[i + 1] < 0xe000)
                one = 0x10000 + ((one - 0xd800) << 10) + (units[++i] - 0xdc00);
            mlibs::utf8::append(out, one);
        }
        env->ReleaseStringChars(string, units);
    }
    return out;
}

void java_committed(JNIEnv* env, jclass, jstring text) { hand({.kind = Event::Kind::committed, .text = text_of(env, text)}); }
void java_composing(JNIEnv* env, jclass, jstring text) { hand({.kind = Event::Kind::composing, .text = text_of(env, text)}); }
void java_pressed(JNIEnv*, jclass, jint key) {
    hand({.kind = Event::Kind::key_down, .key = key});
    hand({.kind = Event::Kind::key_up, .key = key});
}
void java_network(JNIEnv*, jclass) { hand({.kind = Event::Kind::network}); }
void java_overlayed(JNIEnv*, jclass, jint what, jfloat x, jfloat y) {
    constexpr std::array kinds{Event::Kind::overlay_tapped, Event::Kind::overlay_held, Event::Kind::overlay_card, Event::Kind::overlay_outside, Event::Kind::overlay_carried};
    if (what >= 0 && what < static_cast<jint>(kinds.size())) hand({.kind = kinds[static_cast<std::size_t>(what)], .x = x, .y = y});
}

// On the platform's thread, with the activity's environment. A package built without the Java has none of this.
void find_java(ANativeActivity* made) {
    JNIEnv* env = made->env;
    if (host_class || env->PushLocalFrame(8) != 0) return;
    jmethodID get_loader = env->GetMethodID(env->GetObjectClass(made->clazz), "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = get_loader ? env->CallObjectMethod(made->clazz, get_loader) : nullptr;
    jmethodID load = loader ? env->GetMethodID(env->GetObjectClass(loader), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;") : nullptr;
    auto found = load ? static_cast<jclass>(env->CallObjectMethod(loader, load, env->NewStringUTF("org.omui.host.Host"))) : nullptr;
    if (!env->ExceptionCheck() && found) {
        const std::array methods{
            JNINativeMethod{const_cast<char*>("committed"), const_cast<char*>("(Ljava/lang/String;)V"), reinterpret_cast<void*>(java_committed)},
            JNINativeMethod{const_cast<char*>("composing"), const_cast<char*>("(Ljava/lang/String;)V"), reinterpret_cast<void*>(java_composing)},
            JNINativeMethod{const_cast<char*>("pressed"), const_cast<char*>("(I)V"), reinterpret_cast<void*>(java_pressed)},
            JNINativeMethod{const_cast<char*>("networkChanged"), const_cast<char*>("()V"), reinterpret_cast<void*>(java_network)},
            JNINativeMethod{const_cast<char*>("overlayed"), const_cast<char*>("(IFF)V"), reinterpret_cast<void*>(java_overlayed)},
        };
        if (env->RegisterNatives(found, methods.data(), static_cast<jint>(methods.size())) == JNI_OK)
            host_class = static_cast<jclass>(env->NewGlobalRef(found));
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

// `does(env)` with an environment of the calling thread's, attached for as long if it has none. Local references go
// with it.
template <class Does>
void in_java(Does&& does) {
    if (!activity || !activity->vm || !host_class) return;
    JNIEnv* env = nullptr;
    const bool attached = activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK;
    if (attached && activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    if (env->PushLocalFrame(16) == 0) {
        does(env);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
    }
    if (attached) activity->vm->DetachCurrentThread();
}

// A call of one of Host's static methods of the activity (and what follows it).
template <class... With>
void host_call(const char* name, const char* signature, With... with) {
    in_java([&](JNIEnv* env) {
        if (jmethodID method = env->GetStaticMethodID(host_class, name, signature)) env->CallStaticVoidMethod(host_class, method, activity->clazz, with...);
    });
}

// An android.graphics.Bitmap of premultiplied RGBA rows, as ARGB_8888 holds them.
jobject bitmap_of(JNIEnv* env, const std::uint8_t* pixels, int width, int height) {
    jclass bitmaps = env->FindClass("android/graphics/Bitmap");
    jclass configs = env->FindClass("android/graphics/Bitmap$Config");
    if (!bitmaps || !configs) return nullptr;
    jobject config = env->GetStaticObjectField(configs, env->GetStaticFieldID(configs, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
    jobject made = env->CallStaticObjectMethod(
        bitmaps, env->GetStaticMethodID(bitmaps, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;"), width, height, config);
    jobject held = env->NewDirectByteBuffer(const_cast<std::uint8_t*>(pixels), static_cast<jlong>(width) * height * 4);
    if (!made || !held || env->ExceptionCheck()) return nullptr;
    env->CallVoidMethod(made, env->GetMethodID(bitmaps, "copyPixelsFromBuffer", "(Ljava/nio/Buffer;)V"), held);
    return env->ExceptionCheck() ? nullptr : made;
}

void on_focus(ANativeActivity*, int focused) { hand({.kind = Event::Kind::focus, .pointer = focused}); }
void on_start(ANativeActivity*) { hand({.kind = Event::Kind::started}); }
void on_stop(ANativeActivity*) { hand({.kind = Event::Kind::stopped}); }
void on_pause(ANativeActivity*) { hand({.kind = Event::Kind::paused}); }
void on_resume(ANativeActivity*) { hand({.kind = Event::Kind::resumed}); }

void on_destroy(ANativeActivity* gone) {
    // The round over other applications goes with the activity: nothing would answer it.
    if (host_class) {
        if (jmethodID method = gone->env->GetStaticMethodID(host_class, "overlayGone", "(Landroid/app/Activity;)V"))
            gone->env->CallStaticVoidMethod(host_class, method, gone->clazz);
        if (gone->env->ExceptionCheck()) gone->env->ExceptionClear();
    }
    hand({.kind = Event::Kind::destroyed});
    if (activity == gone) activity = nullptr;
}

// The library the activity loaded, as NativeActivity itself finds it: the activity's
// `android.app.lib_name` meta-data ("main" without one). Asked through JNI on the
// platform's thread, while its environment is this activity's.
std::string library_name(ANativeActivity* made) {
    JNIEnv* env = made->env;
    const auto cleared = [&] {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    };
    jclass activity_class = env->GetObjectClass(made->clazz);
    jobject manager = env->CallObjectMethod(made->clazz, env->GetMethodID(activity_class, "getPackageManager", "()Landroid/content/pm/PackageManager;"));
    jobject component = env->CallObjectMethod(made->clazz, env->GetMethodID(activity_class, "getComponentName", "()Landroid/content/ComponentName;"));
    if (cleared() || !manager || !component) return "main";
    constexpr jint get_meta_data = 128;  // PackageManager.GET_META_DATA
    jobject info = env->CallObjectMethod(
        manager, env->GetMethodID(env->GetObjectClass(manager), "getActivityInfo", "(Landroid/content/ComponentName;I)Landroid/content/pm/ActivityInfo;"), component,
        get_meta_data);
    if (cleared() || !info) return "main";
    jobject bundle = env->GetObjectField(info, env->GetFieldID(env->GetObjectClass(info), "metaData", "Landroid/os/Bundle;"));
    if (cleared() || !bundle) return "main";
    jstring key = env->NewStringUTF("android.app.lib_name");
    auto value = static_cast<jstring>(
        env->CallObjectMethod(bundle, env->GetMethodID(env->GetObjectClass(bundle), "getString", "(Ljava/lang/String;)Ljava/lang/String;"), key));
    if (cleared() || !value) return "main";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string name = chars ? chars : "main";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return name;
}

std::string loaded_library;  // "lib<name>.so", from the first activity

// The program's own entry, in this library: its `main`, run on a thread of its own.
void run_program() {
    namespace library = mcpplibs::os::library;
    using Entry = int(int, char**);
    const auto self = library::loaded(loaded_library);
    Entry* entry = self ? self->function<Entry>("main") : nullptr;
    if (!entry) {
        __android_log_write(ANDROID_LOG_ERROR, "omui", "the program has no `main` to run (it must be in the application's library)");
        program_running = false;
        if (activity) ANativeActivity_finish(activity);
        return;
    }
    static char name[] = "omui";
    char* arguments[] = {name, nullptr};
    const int code = entry(1, arguments);
    __android_log_print(ANDROID_LOG_INFO, "omui", "the program ended (%d)", code);
    program_running = false;
    if (activity) ANativeActivity_finish(activity);
}

}  // namespace

bool started_by_activity() { return activity != nullptr; }

std::vector<Event> next(std::chrono::milliseconds wait) {
    std::unique_lock lock(handed);
    const auto ready = [] { return !pending.empty() || woken; };
    if (wait.count() < 0) arrived.wait(lock, ready);
    else arrived.wait_for(lock, wait, ready);
    woken = false;
    std::vector<Event> out(pending.begin(), pending.end());
    pending.clear();
    return out;
}

Display display() {
    const std::scoped_lock lock(window_guard);
    Display out;
    out.density = density.load();
    if (window) {
        out.width = ANativeWindow_getWidth(window);
        out.height = ANativeWindow_getHeight(window);
    }
    out.left = std::clamp(static_cast<int>(content.left), 0, out.width);
    out.top = std::clamp(static_cast<int>(content.top), 0, out.height);
    out.inner_width = std::clamp(static_cast<int>(content.right), 0, out.width) - out.left;
    out.inner_height = std::clamp(static_cast<int>(content.bottom), 0, out.height) - out.top;
    if (out.inner_width <= 0 || out.inner_height <= 0) {  // not told yet: the whole window
        out.left = out.top = 0;
        out.inner_width = out.width;
        out.inner_height = out.height;
    }
    return out;
}

bool present(const std::uint8_t* pixels, int width, int height, std::size_t stride, int left, int top, std::array<std::uint8_t, 4> around) {
    const std::scoped_lock lock(window_guard);
    if (!window || width <= 0 || height <= 0) return false;
    if (geometry_width != -1) {  // the window's own size (0, 0), in RGBA
        ANativeWindow_setBuffersGeometry(window, 0, 0, WINDOW_FORMAT_RGBA_8888);
        geometry_width = geometry_height = -1;
    }
    ANativeWindow_Buffer buffer{};
    if (ANativeWindow_lock(window, &buffer, nullptr) != 0) return false;
    auto* const to = static_cast<std::uint8_t*>(buffer.bits);
    const auto  row_of = [&](int row) { return to + static_cast<std::size_t>(row) * static_cast<std::size_t>(buffer.stride) * 4; };
    const int   from_x = std::clamp(left, 0, static_cast<int>(buffer.width)), from_y = std::clamp(top, 0, static_cast<int>(buffer.height));
    const int   wide = std::min(width, static_cast<int>(buffer.width) - from_x), high = std::min(height, static_cast<int>(buffer.height) - from_y);
    const auto  fill = [&](int row, int from, int until) {
        for (int x = from; x < until; ++x) std::memcpy(row_of(row) + static_cast<std::size_t>(x) * 4, around.data(), 4);
    };
    for (int row = 0; row < buffer.height; ++row) {
        if (row < from_y || row >= from_y + high) {
            fill(row, 0, buffer.width);
            continue;
        }
        fill(row, 0, from_x);
        std::memcpy(row_of(row) + static_cast<std::size_t>(from_x) * 4, pixels + static_cast<std::size_t>(row - from_y) * stride, static_cast<std::size_t>(wide) * 4);
        fill(row, from_x + wide, buffer.width);
    }
    ANativeWindow_unlockAndPost(window);
    return true;
}

void keyboard(bool shown) {
    if (host_class) host_call("type", "(Landroid/app/Activity;Z)V", static_cast<jboolean>(shown));
    else ask(shown ? show_keyboard : hide_keyboard);
}

void watch_network() { host_call("watchNetwork", "(Landroid/content/Context;)V"); }

bool may_overlay() {
    bool may = false;
    in_java([&](JNIEnv* env) {
        if (jmethodID method = env->GetStaticMethodID(host_class, "mayOverlay", "(Landroid/content/Context;)Z"))
            may = env->CallStaticBooleanMethod(host_class, method, activity->clazz) == JNI_TRUE;
    });
    return may;
}

void allow_overlay() { host_call("askOverlay", "(Landroid/app/Activity;)V"); }

void overlay_round(const std::uint8_t* pixels, int width, int height, std::uint32_t ring, int card_width, int card_height) {
    in_java([&](JNIEnv* env) {
        jobject face = bitmap_of(env, pixels, width, height);
        jmethodID method = face ? env->GetStaticMethodID(host_class, "overlayRound", "(Landroid/app/Activity;Landroid/graphics/Bitmap;III)V") : nullptr;
        if (method) env->CallStaticVoidMethod(host_class, method, activity->clazz, face, static_cast<jint>(ring), static_cast<jint>(card_width), static_cast<jint>(card_height));
    });
}

void overlay_card(const std::uint8_t* pixels, int width, int height) {
    in_java([&](JNIEnv* env) {
        jobject card = pixels ? bitmap_of(env, pixels, width, height) : nullptr;
        jmethodID method = env->GetStaticMethodID(host_class, "overlayCard", "(Landroid/app/Activity;Landroid/graphics/Bitmap;)V");
        if (method && (card || !pixels)) env->CallStaticVoidMethod(host_class, method, activity->clazz, card);
    });
}

void overlay_gone() { host_call("overlayGone", "(Landroid/app/Activity;)V"); }
void come_back() { host_call("comeBack", "(Landroid/app/Activity;)V"); }
void bars_upon(bool light_ground) { ask(light_ground ? light_bars : dark_bars); }

void wake() {
    {
        const std::scoped_lock lock(handed);
        woken = true;
    }
    arrived.notify_all();
}

std::filesystem::path files_directory() {
    return activity && activity->internalDataPath ? std::filesystem::path(activity->internalDataPath) : std::filesystem::path();
}

Carried carried() {
    Carried out;
    if (!activity || !activity->vm) return out;
    JNIEnv* env = nullptr;
    const bool attached = activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK;
    if (attached && activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return out;
    if (env->PushLocalFrame(32) == 0) {
        const auto failed = [env] {
            if (!env->ExceptionCheck()) return false;
            env->ExceptionClear();
            return true;
        };
        const auto call = [&](jobject on, const char* name, const char* signature, auto... with) -> jobject {
            if (!on || failed()) return nullptr;
            jmethodID method = env->GetMethodID(env->GetObjectClass(on), name, signature);
            jobject got = method ? env->CallObjectMethod(on, method, with...) : nullptr;
            return failed() ? nullptr : got;
        };
        const auto text = [env](jobject string) -> std::string {
            if (!string) return {};
            const char* chars = env->GetStringUTFChars(static_cast<jstring>(string), nullptr);
            std::string got = chars ? chars : "";
            if (chars) env->ReleaseStringUTFChars(static_cast<jstring>(string), chars);
            return got;
        };
        const auto field = [&](jobject on, const char* name) {
            if (!on) return std::string();
            jfieldID id = env->GetFieldID(env->GetObjectClass(on), name, "Ljava/lang/String;");
            return failed() || !id ? std::string() : text(env->GetObjectField(on, id));
        };
        jobject info = call(activity->clazz, "getApplicationInfo", "()Landroid/content/pm/ApplicationInfo;");
        out.libraries = field(info, "nativeLibraryDir");
        out.package = field(info, "sourceDir");
        jobject manager = call(activity->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", env->NewStringUTF("connectivity"));
        jobject network = call(manager, "getActiveNetwork", "()Landroid/net/Network;");
        jobject link = network ? call(manager, "getLinkProperties", "(Landroid/net/Network;)Landroid/net/LinkProperties;", network) : nullptr;
        jobject servers = call(link, "getDnsServers", "()Ljava/util/List;");
        if (servers) {
            jclass list = env->GetObjectClass(servers);
            const jint count = env->CallIntMethod(servers, env->GetMethodID(list, "size", "()I"));
            for (jint i = 0; !failed() && i < count; ++i) {
                jobject address = env->CallObjectMethod(servers, env->GetMethodID(list, "get", "(I)Ljava/lang/Object;"), i);
                if (failed()) break;
                if (std::string server = text(call(address, "getHostAddress", "()Ljava/lang/String;")); !server.empty()) out.name_servers.push_back(std::move(server));
            }
        }
        failed();
        env->PopLocalFrame(nullptr);
    }
    if (attached) activity->vm->DetachCurrentThread();
    return out;
}

std::filesystem::path unpack_assets(std::string_view directory) {
    const std::filesystem::path into = files_directory() / directory;
    if (!activity || !activity->assetManager || into.empty()) return {};
    std::error_code error;
    std::filesystem::create_directories(into, error);
    const std::string from(directory);
    AAssetDir* listing = AAssetManager_openDir(activity->assetManager, from.c_str());
    if (!listing) return {};
    while (const char* name = AAssetDir_getNextFileName(listing)) {
        const std::string asset = from + "/" + name;
        AAsset* file = AAssetManager_open(activity->assetManager, asset.c_str(), AASSET_MODE_STREAMING);
        if (!file) continue;
        const auto length = static_cast<std::uintmax_t>(AAsset_getLength64(file));
        const std::filesystem::path to = into / name;
        if (std::filesystem::file_size(to, error) != length || error) {
            error.clear();
            std::ofstream out(to, std::ios::binary | std::ios::trunc);
            std::array<char, 65536> chunk{};
            for (int read = 0; (read = AAsset_read(file, chunk.data(), chunk.size())) > 0;) out.write(chunk.data(), read);
        }
        AAsset_close(file);
    }
    AAssetDir_close(listing);
    return into;
}

void leave() { ask(to_back); }

void log(std::string_view text) {
    const std::string line(text);
    __android_log_write(ANDROID_LOG_INFO, "omui", line.c_str());
}

}  // namespace omui::android::native

// The platform's entry: the activity's callbacks, and the program started once.
extern "C" [[gnu::visibility("default")]] void ANativeActivity_onCreate(ANativeActivity* made, void*, std::size_t) {
    using namespace omui::android::native;
    activity = made;
    made->callbacks->onNativeWindowCreated = on_window_created;
    made->callbacks->onNativeWindowDestroyed = on_window_destroyed;
    made->callbacks->onNativeWindowResized = on_window_resized;
    made->callbacks->onInputQueueCreated = on_input_created;
    made->callbacks->onInputQueueDestroyed = on_input_destroyed;
    made->callbacks->onConfigurationChanged = on_configuration_changed;
    made->callbacks->onContentRectChanged = on_content_changed;
    choreographer = AChoreographer_getInstance();
    made->callbacks->onWindowFocusChanged = on_focus;
    made->callbacks->onStart = on_start;
    made->callbacks->onStop = on_stop;
    find_java(made);
    made->callbacks->onPause = on_pause;
    made->callbacks->onResume = on_resume;
    made->callbacks->onDestroy = on_destroy;
    read_density();
    if (!program_running.exchange(true)) {
        loaded_library = std::format("lib{}.so", library_name(made));
        std::thread(run_program).detach();
    }
}
