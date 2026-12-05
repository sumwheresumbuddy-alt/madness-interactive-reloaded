package com.studiominus.mirsmoke;

import android.app.Activity;
import android.os.Bundle;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.TextView;
import android.widget.FrameLayout;

public final class MainActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("mir_egl_smoke"); }
    private TextView status;

    private static native String renderOneFrame(android.view.Surface surface);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        FrameLayout root = new FrameLayout(this);
        SurfaceView view = new SurfaceView(this);
        status = new TextView(this);
        status.setText("Waiting for Android graphics surface…");
        status.setTextColor(0xffffffff);
        status.setTextSize(18);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        root.addView(status);
        setContentView(root);
        view.getHolder().addCallback(this);
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        status.setText(renderOneFrame(holder.getSurface()));
    }
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) { }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        status.setText("Surface destroyed");
    }
}
