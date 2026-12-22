package com.orbiter.mobile;

import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;
import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

public class OrbiterActivity extends SDLActivity {
    private static final String TAG = "OrbiterActivity";
    private static final String ASSET_VERSION = "0.8.0-stage8";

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
        extractOrbiterAssetsIfNeeded();
        super.onCreate(savedInstanceState);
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
                byte[] buf = new byte[(int) stamp.length()];
                try (InputStream is = new java.io.FileInputStream(stamp)) {
                    int n = is.read(buf);
                    if (n > 0 && ASSET_VERSION.equals(new String(buf, 0, n, StandardCharsets.UTF_8).trim())) {
                        return;
                    }
                }
            } catch (IOException ignored) {
            }
        }

        Log.i(TAG, "Extracting Orbiter runtime assets to " + dataDir.getAbsolutePath());
        if (!dataDir.exists()) {
            dataDir.mkdirs();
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
            // Leaf file
            File parent = outDir.getParentFile();
            if (parent != null && !parent.exists()) {
                parent.mkdirs();
            }
            try (InputStream in = am.open(assetPath);
                 FileOutputStream out = new FileOutputStream(outDir)) {
                byte[] buffer = new byte[16384];
                int read;
                while ((read = in.read(buffer)) != -1) {
                    out.write(buffer, 0, read);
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
