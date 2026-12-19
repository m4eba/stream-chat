package com.streamchat.app;

import android.Manifest;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.Bundle;
import android.view.WindowManager;

import com.google.zxing.BarcodeFormat;
import com.journeyapps.barcodescanner.DecoratedBarcodeView;
import com.journeyapps.barcodescanner.DefaultDecoderFactory;

import java.util.Collections;

/**
 * Scans the QR codes the desktop app shows in turn, until it has them all.
 */
public class SyncScanActivity extends Activity {
    private static final int CAMERA_REQUEST = 1;

    private DecoratedBarcodeView scanner;
    private String lastCode;

    private static native void reset();

    // Returns the text to show, or null when all codes are there
    private static native String addCode(String code);

    public static void open(Context context) {
        context.startActivity(new Intent(context, SyncScanActivity.class));
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (savedInstanceState != null) {
            // Android restarted the app with this screen in front, but without Qt
            finish();
            return;
        }
        reset();

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        scanner = new DecoratedBarcodeView(this);
        scanner.setBackgroundColor(Color.BLACK);
        scanner.setFitsSystemWindows(true);
        scanner.getBarcodeView().setDecoderFactory(
            new DefaultDecoderFactory(Collections.singletonList(BarcodeFormat.QR_CODE)));
        scanner.setStatusText("Point the camera at the code on your desktop");
        setContentView(scanner);
        scanner.decodeContinuous(result -> onCode(result.getText()));

        if (!hasCamera()) requestPermissions(new String[] {Manifest.permission.CAMERA}, CAMERA_REQUEST);
    }

    private boolean hasCamera() {
        return checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED;
    }

    private void onCode(String code) {
        if (isFinishing() || code == null || code.equals(lastCode)) return;
        lastCode = code;
        String status = addCode(code);
        if (status == null) finish();
        else scanner.setStatusText(status);
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (!hasCamera())
            scanner.setStatusText("Allow StreamChat to use the camera in Android's settings to scan the code");
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (scanner != null && hasCamera()) scanner.resume();
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (scanner != null) scanner.pause();
    }
}
