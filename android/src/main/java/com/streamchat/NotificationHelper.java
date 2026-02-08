package com.streamchat;

import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import androidx.core.app.NotificationCompat;
import androidx.core.app.NotificationManagerCompat;

/**
 * Helper class for showing notifications.
 * Called from C++ via JNI.
 */
public class NotificationHelper {

    private static final String CHANNEL_ID_LIVE = "streamchat_live";
    private static final String CHANNEL_NAME = "Live Notifications";
    private static int notificationId = 0;

    /**
     * Create notification channels (Android 8+).
     */
    public static void createChannels(Context context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationChannel channel = new NotificationChannel(
                CHANNEL_ID_LIVE,
                CHANNEL_NAME,
                NotificationManager.IMPORTANCE_DEFAULT
            );
            channel.setDescription("Notifications when followed channels go live");

            NotificationManager manager = context.getSystemService(NotificationManager.class);
            if (manager != null) {
                manager.createNotificationChannel(channel);
            }
        }
    }

    /**
     * Show a notification.
     * Called from C++ via JNI.
     */
    public static void show(Context context, String title, String body) {
        createChannels(context);

        Intent intent = context.getPackageManager()
            .getLaunchIntentForPackage(context.getPackageName());
        PendingIntent pendingIntent = PendingIntent.getActivity(
            context, 0, intent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
        );

        NotificationCompat.Builder builder = new NotificationCompat.Builder(context, CHANNEL_ID_LIVE)
            .setSmallIcon(android.R.drawable.ic_dialog_info) // Use app icon in production
            .setContentTitle(title)
            .setContentText(body)
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
            .setContentIntent(pendingIntent)
            .setAutoCancel(true);

        NotificationManagerCompat manager = NotificationManagerCompat.from(context);
        try {
            manager.notify(notificationId++, builder.build());
        } catch (SecurityException e) {
            // Notification permission not granted
        }
    }

    /**
     * Show a live notification for a channel.
     */
    public static void showLiveNotification(Context context, String channelName, String gameName) {
        String body = gameName != null && !gameName.isEmpty()
            ? "Playing " + gameName
            : "Just went live!";
        show(context, channelName + " is live!", body);
    }
}
