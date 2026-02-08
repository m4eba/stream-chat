package com.streamchat;

import android.app.PictureInPictureParams;
import android.content.Intent;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Rational;
import org.qtproject.qt.android.bindings.QtActivity;

/**
 * Main activity with PiP support and OAuth handling.
 */
public class StreamChatActivity extends QtActivity {

    private static final int REQUEST_QR_SCAN = 1001;
    private boolean isInPipMode = false;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Create notification channels
        NotificationHelper.createChannels(this);

        // Handle deep link on startup
        handleIntent(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        handleIntent(intent);
    }

    private void handleIntent(Intent intent) {
        if (intent == null) return;

        Uri uri = intent.getData();
        if (uri != null) {
            String scheme = uri.getScheme();
            String host = uri.getHost();

            if ("streamchat".equals(scheme)) {
                if ("oauth".equals(host) || "twitch".equals(host) || "kick".equals(host)) {
                    // Handle OAuth callback
                    String code = uri.getQueryParameter("code");
                    String state = uri.getQueryParameter("state");
                    if (code != null) {
                        handleOAuthCallback(host, code, state);
                    }
                }
            }
        }
    }

    /**
     * Called from C++ to enter PiP mode.
     */
    public void enterPipMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            PictureInPictureParams params = new PictureInPictureParams.Builder()
                .setAspectRatio(new Rational(16, 9))
                .build();
            enterPictureInPictureMode(params);
        }
    }

    /**
     * Called from C++ to update PiP params.
     */
    public void updatePipParams(int width, int height) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && isInPictureInPictureMode()) {
            PictureInPictureParams params = new PictureInPictureParams.Builder()
                .setAspectRatio(new Rational(width, height))
                .build();
            setPictureInPictureParams(params);
        }
    }

    @Override
    public void onPictureInPictureModeChanged(boolean isInPictureInPictureMode, Configuration newConfig) {
        super.onPictureInPictureModeChanged(isInPictureInPictureMode, newConfig);
        isInPipMode = isInPictureInPictureMode;
        onPipModeChanged(isInPictureInPictureMode);
    }

    /**
     * Start QR code scanner.
     */
    public void startQRScanner() {
        QRScannerActivity.startScanner(this, REQUEST_QR_SCAN);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);

        if (requestCode == REQUEST_QR_SCAN && resultCode == RESULT_OK && data != null) {
            String contents = data.getStringExtra("SCAN_RESULT");
            if (contents != null) {
                onQRCodeScanned(contents);
            }
        }
    }

    // Native methods - implemented in C++
    private native void handleOAuthCallback(String platform, String code, String state);
    private native void onPipModeChanged(boolean isInPip);
    private native void onQRCodeScanned(String contents);
}
