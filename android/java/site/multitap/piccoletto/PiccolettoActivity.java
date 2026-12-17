package site.multitap.piccoletto;

import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.util.Log;
import android.view.InputDevice;

import java.util.ArrayList;
import java.util.Arrays;

import org.libsdl.app.SDLActivity;

// piccoletto's activity: SDL's activity with SDL3 linked statically into
// libmain.so, so only "main" is loaded. Everything else (files, orientation,
// full screen) is done from the native side through SDL, except the APK's
// install time, which only Java can read.
public class PiccolettoActivity extends SDLActivity {
    private static final String TAG = "piccoletto";

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);   // loads libmain.so: nativeSetenv works from here on
        if (mBrokenLibraries) {
            return;
        }
        // When this APK was installed: the shader presets it ships are copied
        // out of it again only when this changes (frontends-common's app_assets).
        try {
            long installed = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            nativeSetenv("MULTITAP_APK_STAMP", Long.toString(installed));
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, "can't read the package's update time: shader presets copied at every start");
        }
        // The default DEVICE NAME (hosts-common's platform_host_name, as
        // piccolo's): the name the user gave the device, as the desktop uses
        // the host name: "<NAME> (piccoletto)".
        nativeSetenv("MULTITAP_DEVICE_NAME", deviceName());
    }

    // The device's name as Settings > About shows it (Settings.Global
    // DEVICE_NAME, API 25; read by its key, "device_name", which builds
    // before 25 may have too), else the model ("Pixel 8"). As piccolo's.
    private String deviceName() {
        String name = null;
        try {
            name = Settings.Global.getString(getContentResolver(), "device_name");
        } catch (Exception e) {
            Log.w(TAG, "can't read the device name: the model is used");
        }
        if (name == null || name.trim().isEmpty()) {
            name = Build.MODEL;
        }
        return name != null ? name.trim() : "";
    }

    // A real keyboard, with letters (platform_has_keyboard: the button guide's
    // line shows with one). Not Android's own virtual one, a gamepad that says
    // it has keys, nor the power and volume keys. As piccolo's.
    public boolean hasKeyboard() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual() || device.supportsSource(InputDevice.SOURCE_GAMEPAD)) {
                continue;
            }
            if (device.supportsSource(InputDevice.SOURCE_KEYBOARD)
                && device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC) {
                return true;
            }
        }
        return false;
    }

    // The desktop's testing flags (--screen gamepad, --aspect 2:3, ...) from
    // the launch intent, to look at a screen without tapping through:
    //   adb shell am start -S -n site.multitap.piccoletto/.PiccolettoActivity --es args "--screen gamepad"
    // Opened from piccoletto://pair: --pair-link (a link naming a piccolo and
    // its beacon; not used for pairing since 2026-11-22, kept for the links to
    // come: app_ui_modes.cpp's open_link).
    @Override
    protected String[] getArguments() {
        ArrayList<String> list = new ArrayList<String>();
        String args = getIntent() != null ? getIntent().getStringExtra("args") : null;
        if (args != null && !args.trim().isEmpty()) {
            list.addAll(Arrays.asList(args.trim().split("\\s+")));
        }
        String link = pairLink(getIntent());
        if (link != null) {
            list.add("--pair-link");
            list.add(link);
        }
        String join = joinLink(getIntent());
        if (join != null) {
            list.add("--join");
            list.add(join);
        }
        return list.toArray(new String[0]);
    }

    // Already running (singleInstance): the link reaches the app as dropped
    // text (SDL_EVENT_DROP_FILE; app_ui_modes.cpp's open_link).
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        String link = pairLink(intent);
        if (link == null) {
            link = joinLink(intent);
        }
        if (link != null) {
            SDLActivity.onNativeDropFile(link);
        }
    }

    // SEND CODE (PAIR across the internet): Android's share sheet with the
    // code, to get it to whoever sits at the piccolo. Called from app_pair.cpp
    // through JNI on SDL's thread; the chooser opens on the UI thread.
    public void shareText(final String text) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("text/plain");
                send.putExtra(Intent.EXTRA_TEXT, text);
                startActivity(Intent.createChooser(send, null));
            }
        });
    }

    // Back on HOME with nothing open: piccoletto goes to the background (as
    // Android's home button), it doesn't quit. Called from platform.cpp
    // through JNI on SDL's thread; done on the UI thread.
    public void toBackground() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                moveTaskToBack(true);
            }
        });
    }

    // piccoletto://pair?k=..&b=.. as the pair link the app reads
    // (https://get-piccolo.app/pair/#k=..&b=..); null if it isn't one.
    private static String pairLink(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction())) {
            return null;
        }
        Uri data = intent.getData();
        if (data == null || !"piccoletto".equals(data.getScheme()) || !"pair".equals(data.getHost())) {
            return null;
        }
        String fields = data.getEncodedQuery();
        if (fields == null || fields.isEmpty()) {
            return null;
        }
        return "https://get-piccolo.app/pair/#" + fields;
    }

    // piccoletto://join/<room>?t=<token>[&b=<beacon>] as it came (net_guest.h
    // reads that form); null if it isn't one. Checked again in C++.
    private static String joinLink(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction())) {
            return null;
        }
        Uri data = intent.getData();
        if (data == null || !"piccoletto".equals(data.getScheme()) || !"join".equals(data.getHost())) {
            return null;
        }
        String text = data.toString();
        return text.length() <= 256 ? text : null;
    }
}
