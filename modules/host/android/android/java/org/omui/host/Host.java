package org.omui.host;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.view.ViewGroup;
import android.view.inputmethod.InputMethodManager;

/**
 * What omui.host.android asks of Android that only Java can answer. Each method is called from the program's thread and
 * done on the activity's; what happens comes back through the native methods, which omui registers. Nothing of the
 * interface is drawn here: the pictures are omui's.
 */
public final class Host {
    static native void committed(String text);
    static native void composing(String text);
    static native void pressed(int keyCode);
    static native void networkChanged();
    static native void overlayed(int what, float x, float y);

    private static TextInput input;
    private static Overlay overlay;
    private static boolean watching;

    private Host() {}

    /** The soft keyboard, writing into a view that takes what an input method composes and commits. */
    public static void type(final Activity activity, final boolean shown) {
        activity.runOnUiThread(() -> {
            if (input == null || input.getContext() != activity) {  // (another activity, after this one was destroyed)
                input = new TextInput(activity);
                activity.addContentView(input, new ViewGroup.LayoutParams(1, 1));
            }
            InputMethodManager methods = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
            if (shown) {
                input.requestFocus();
                methods.showSoftInput(input, 0);
            } else {
                methods.hideSoftInputFromWindow(input.getWindowToken(), 0);
                input.clearFocus();
            }
        });
    }

    /** networkChanged() each time the default network or its addresses change. */
    public static void watchNetwork(final Context context) {
        if (watching) return;
        // (The application's: the callback outlives an activity.)
        ConnectivityManager networks = (ConnectivityManager) context.getApplicationContext().getSystemService(Context.CONNECTIVITY_SERVICE);
        if (networks == null) return;
        try {
            networks.registerDefaultNetworkCallback(new ConnectivityManager.NetworkCallback() {
                @Override
                public void onLinkPropertiesChanged(Network network, LinkProperties link) {
                    networkChanged();
                }
            });
            watching = true;
        } catch (SecurityException none) {
            // Without ACCESS_NETWORK_STATE the application is told of no network at all.
        }
    }

    /** Whether the person lets the application show over others. */
    public static boolean mayOverlay(Context context) {
        // (The overlay's window is Android 8's; before it there is none.)
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && Settings.canDrawOverlays(context);
    }

    /** The system's page where the person allows it. */
    public static void askOverlay(final Activity activity) {
        activity.runOnUiThread(() -> activity.startActivity(
                new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:" + activity.getPackageName()))));
    }

    /** The round over other applications: shown, or its picture another. */
    public static void overlayRound(final Activity activity, final Bitmap face, final int ring, final int wide, final int high) {
        activity.runOnUiThread(() -> {
            if (!mayOverlay(activity)) return;
            if (overlay == null) overlay = new Overlay(activity.getApplicationContext());
            overlay.round(face, ring, wide, high);
        });
    }

    /** What a hold opened, in the window about the round; none: closed. */
    public static void overlayCard(final Activity activity, final Bitmap card) {
        activity.runOnUiThread(() -> {
            if (overlay != null) overlay.card(card);
        });
    }

    public static void overlayGone(final Activity activity) {
        activity.runOnUiThread(() -> {
            if (overlay != null) overlay.remove();
        });
    }

    /** The application in front again. */
    public static void comeBack(final Activity activity) {
        activity.runOnUiThread(() -> {
            Intent back = activity.getPackageManager().getLaunchIntentForPackage(activity.getPackageName());
            if (back == null) return;
            back.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
            activity.startActivity(back);
        });
    }
}
