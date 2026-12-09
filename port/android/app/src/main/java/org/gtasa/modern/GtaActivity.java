package org.gtasa.modern;

import android.Manifest;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.system.Os;
import android.system.OsConstants;
import android.view.WindowManager;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileDescriptor;

/** Gives the game its folder (/sdcard/gtasa-pc, a copy of the PC 1.0 game) and keeps its log there. */
public class GtaActivity extends SDLActivity {
    private File folder() {
        return new File(Environment.getExternalStorageDirectory(), "gtasa-pc");
    }

    private boolean hasStorage() {
        if (Build.VERSION.SDK_INT >= 30)
            return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    @Override
    protected void onCreate(Bundle state) {
        boolean allowed = hasStorage();
        if (allowed)
            prepare();
        super.onCreate(state);
        if (Build.VERSION.SDK_INT >= 28 && getWindow() != null) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        if (!allowed) {
            Toast.makeText(this, "Beri izin akses file, lalu buka lagi", Toast.LENGTH_LONG).show();
            if (Build.VERSION.SDK_INT >= 30)
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
            else
                requestPermissions(new String[] {Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
            finish();
        } else if (!new File(folder(), "models").exists() && !new File(folder(), "MODELS").exists()) {
            Toast.makeText(this, "Salin game PC 1.0 ke " + folder(), Toast.LENGTH_LONG).show();
        }
    }

    private void prepare() {
        File user = new File(folder(), "userfiles");
        user.mkdirs();
        try {
            Os.setenv("GTASA_USER_DIR", user.getPath(), true);
            Os.setenv("HOME", user.getPath(), true);
            // the game's messages (stderr) to a file
            FileDescriptor log = Os.open(new File(folder(), "log.txt").getPath(),
                    OsConstants.O_WRONLY | OsConstants.O_CREAT | OsConstants.O_TRUNC, 0644);
            Os.dup2(log, 2);
            Os.close(log);
        } catch (Exception e) {
            android.util.Log.e("GtaActivity", "setup", e);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"c++_shared", "openal", "SDL2", "main"};
    }

    @Override
    protected String[] getArguments() {
        return new String[] {"--data", folder().getPath()};
    }
}
