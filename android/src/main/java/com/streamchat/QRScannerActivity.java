package com.streamchat;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import com.journeyapps.barcodescanner.CaptureActivity;
import com.journeyapps.barcodescanner.DecoratedBarcodeView;

/**
 * QR code scanner activity using ZXing.
 */
public class QRScannerActivity extends CaptureActivity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
    }

    @Override
    protected DecoratedBarcodeView initializeContent() {
        return super.initializeContent();
    }

    /**
     * Start QR scanner and return result.
     */
    public static void startScanner(Activity activity, int requestCode) {
        Intent intent = new Intent(activity, QRScannerActivity.class);
        activity.startActivityForResult(intent, requestCode);
    }
}
