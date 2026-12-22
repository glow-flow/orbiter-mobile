package com.orbiter.mobile;

import android.content.Context;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.util.Log;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.CountDownLatch;

public class OrbiterActivity extends SDLActivity {
    private static final String TAG = "OrbiterActivity";
    private static final String ASSET_VERSION = "0.8.5-bootfix";
    private static volatile OrbiterActivity sInstance;
    private final CountDownLatch assetsReadyLatch = new CountDownLatch(1);

    // Called from native AndroidTouchUI via JNI for tactile flight feedback
    public static void triggerHaptic(int durationMs, int amplitude) {
        OrbiterActivity act = sInstance;
        if (act == null || durationMs <= 0) return;
        try {
            Vibrator vib = (Vibrator) act.getSystemService(Context.VIBRATOR_SERVICE);
            if (vib == null || !vib.hasVibrator()) return;
            int clampedMs = Math.max(10, Math.min(durationMs, 400));
            int clampedAmp = Math.max(1, Math.min(amplitude, 255));
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                if (vib.hasAmplitudeControl()) {
                    vib.vibrate(VibrationEffect.createOneShot(clampedMs, clampedAmp));
                } else {
                    vib.vibrate(VibrationEffect.createOneShot(clampedMs, VibrationEffect.DEFAULT_AMPLITUDE));
                }
            }
        } catch (Throwable ignored) {
            // Never crash simulation on OEM vibrator quirks
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "c++_shared",
            "SDL2",
            "Orbiter",
            "main"
        };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sInstance = this;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }

        // Extract assets on a background thread so UI thread never hits ANR.
        // SDLThread awaits assetsReadyLatch in getArguments() before calling SDL_main().
        new Thread(() -> {
            try {
                extractOrbiterAssetsIfNeeded();
            } finally {
                assetsReadyLatch.countDown();
            }
        }, "OrbiterAssetExtractor").start();

        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getArguments() {
        try {
            assetsReadyLatch.await();
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            Log.e(TAG, "Interrupted while waiting for asset extraction", e);
        }
        return super.getArguments();
    }

    private void extractOrbiterAssetsIfNeeded() {
        File base = getExternalFilesDir(null);
        if (base == null) {
            base = getFilesDir();
        }
        File dataDir = new File(base, "orbiter_data");
        File stamp = new File(dataDir, ".asset_version");

        if (stamp.exists()) {
            try {
                byte[] buf = new byte[(int) Math.min(stamp.length(), 256)];
                try (InputStream is = new java.io.FileInputStream(stamp)) {
                    int n = is.read(buf);
                    if (n > 0 && ASSET_VERSION.equals(new String(buf, 0, n, StandardCharsets.UTF_8).trim())) {
                        return;
                    }
                }
            } catch (IOException e) {
                Log.w(TAG, "Failed to read asset version stamp, re-extracting", e);
            }
        }

        Log.i(TAG, "Extracting Orbiter runtime assets to " + dataDir.getAbsolutePath());
        if (!dataDir.exists() && !dataDir.mkdirs()) {
            Log.e(TAG, "Failed to create data directory: " + dataDir.getAbsolutePath());
        }

        try {
            copyAssetFolder(getAssets(), "orbiter", dataDir);
            writeDefaultConfigIfMissing(dataDir);
            try (FileOutputStream fos = new FileOutputStream(stamp)) {
                fos.write(ASSET_VERSION.getBytes(StandardCharsets.UTF_8));
            }
            Log.i(TAG, "Orbiter runtime assets extracted successfully.");
        } catch (IOException e) {
            Log.e(TAG, "Failed to extract Orbiter assets", e);
        }
    }

    private void writeDefaultConfigIfMissing(File dataDir) throws IOException {
        File cfg = new File(dataDir, "Orbiter_NG.cfg");
        if (cfg.exists()) return;
        String content =
            "; === Orbiter Mobile (Android arm64-v8a / GLES 3.2) ===\n" +
            "EchoAllParams = FALSE\n" +
            "VideoPlugin = OGLClient\n" +
            "ActiveModules = XRSound\n";
        try (FileOutputStream fos = new FileOutputStream(cfg)) {
            fos.write(content.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static void copyAssetFolder(AssetManager am, String assetPath, File outDir) throws IOException {
        String[] entries = am.list(assetPath);
        if (entries == null || entries.length == 0) {
            // Either a leaf file or an empty asset directory
            try (InputStream in = am.open(assetPath)) {
                File parent = outDir.getParentFile();
                if (parent != null && !parent.exists()) {
                    parent.mkdirs();
                }
                try (FileOutputStream out = new FileOutputStream(outDir)) {
                    byte[] buffer = new byte[32768];
                    int read;
                    while ((read = in.read(buffer)) != -1) {
                        out.write(buffer, 0, read);
                    }
                }
            } catch (FileNotFoundException e) {
                // Empty asset directory: create directory and continue without failing
                if (!outDir.exists()) {
                    outDir.mkdirs();
                }
            }
            return;
        }

        if (!outDir.exists()) {
            outDir.mkdirs();
        }
        for (String entry : entries) {
            copyAssetFolder(am, assetPath + "/" + entry, new File(outDir, entry));
        }
    }
}
