package org.voyabon.player;

import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

import org.libsdl.app.SDLActivity;

/**
 * SDLActivity subclass for the Voyabon player (M8.5 mobile build path).
 *
 * The APK bundles a Voyabon project or package under assets/voyabon/. The
 * player's project/rules stack reads ordinary filesystem paths, so on the
 * first call to getArguments() this activity extracts the bundled tree into
 * the app's internal files directory and passes that directory to SDL_main.
 * The player auto-detects a package via build-manifest.json or a raw project
 * via project.json, and only reads the extracted files.
 */
public class VoyabonActivity extends SDLActivity {
    private static final String TAG = "VoyabonActivity";
    private static final String BUNDLED_ASSETS = "voyabon";

    private volatile String projectPath;

    @Override
    protected String[] getArguments() {
        String path = projectPath;
        if (path == null) {
            synchronized (this) {
                path = projectPath;
                if (path == null) {
                    try {
                        File target = new File(getFilesDir(), BUNDLED_ASSETS);
                        deleteRecursively(target);
                        copyAssetTree(BUNDLED_ASSETS, target);
                        path = target.getAbsolutePath();
                    } catch (IOException | RuntimeException e) {
                        Log.e(TAG, "failed to extract bundled project from APK assets", e);
                        path = "";
                    }
                    projectPath = path;
                }
            }
        }
        if (path == null || path.isEmpty()) {
            return new String[0];
        }
        return new String[] { path };
    }

    private static void deleteRecursively(File file) {
        if (file == null || !file.exists()) {
            return;
        }
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteRecursively(child);
            }
        }
        if (!file.delete()) {
            Log.w(TAG, "could not delete " + file.getAbsolutePath());
        }
    }

    private void copyAssetTree(String assetPath, File destination) throws IOException {
        String[] children = getAssets().list(assetPath);
        if (children == null || children.length == 0) {
            copyAssetFile(assetPath, destination);
            return;
        }
        if (!destination.isDirectory() && !destination.mkdirs()) {
            throw new IOException("cannot create directory " + destination.getAbsolutePath());
        }
        for (String child : children) {
            copyAssetTree(assetPath + "/" + child, new File(destination, child));
        }
    }

    private void copyAssetFile(String assetPath, File destination) throws IOException {
        File parent = destination.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
            throw new IOException("cannot create directory " + parent.getAbsolutePath());
        }
        try (InputStream in = getAssets().open(assetPath);
             OutputStream out = new FileOutputStream(destination)) {
            byte[] buffer = new byte[8192];
            int count;
            while ((count = in.read(buffer)) > 0) {
                out.write(buffer, 0, count);
            }
        }
    }
}
