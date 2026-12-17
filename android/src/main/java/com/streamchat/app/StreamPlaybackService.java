package com.streamchat.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.graphics.Color;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

import androidx.annotation.Nullable;
import androidx.core.app.NotificationCompat;
import androidx.media3.common.Player;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.session.MediaSession;
import androidx.media3.session.MediaSessionService;

/**
 * Foreground service for background audio playback.
 * Allows audio to continue when screen is off or app is in background.
 */
public class StreamPlaybackService extends Service {
    private static final String TAG = "StreamPlaybackService";
    private static final String CHANNEL_ID = "stream_playback_channel";
    private static final int NOTIFICATION_ID = 1001;

    private MediaSession mediaSession;
    private int currentPlayerId = -1;
    private String currentTitle = "Stream";

    @Override
    public void onCreate() {
        super.onCreate();
        createNotificationChannel();
        Log.d(TAG, "Service created");
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent == null) {
            return START_NOT_STICKY;
        }

        String action = intent.getAction();
        if (action == null) {
            return START_NOT_STICKY;
        }

        switch (action) {
            case "START":
                currentPlayerId = intent.getIntExtra("playerId", -1);
                currentTitle = intent.getStringExtra("title");
                if (currentTitle == null) currentTitle = "Stream";
                startForegroundPlayback();
                break;

            case "STOP":
                stopForegroundPlayback();
                break;

            case "PAUSE":
                pausePlayback();
                break;

            case "RESUME":
                resumePlayback();
                break;
        }

        return START_NOT_STICKY;
    }

    private void startForegroundPlayback() {
        if (currentPlayerId < 0) {
            Log.e(TAG, "Invalid player ID");
            stopSelf();
            return;
        }

        ExoPlayer player = StreamPlayerManager.getInstance(this).getPlayer(currentPlayerId);
        if (player == null) {
            Log.e(TAG, "Player not found: " + currentPlayerId);
            stopSelf();
            return;
        }

        // Create media session
        mediaSession = new MediaSession.Builder(this, player)
            .build();

        // Create notification with media controls
        Notification notification = buildNotification();
        startForeground(NOTIFICATION_ID, notification);

        Log.d(TAG, "Started foreground playback for player " + currentPlayerId);
    }

    private void stopForegroundPlayback() {
        if (mediaSession != null) {
            mediaSession.release();
            mediaSession = null;
        }
        stopForeground(true);
        stopSelf();
        Log.d(TAG, "Stopped foreground playback");
    }

    private void pausePlayback() {
        if (currentPlayerId >= 0) {
            ExoPlayer player = StreamPlayerManager.getInstance(this).getPlayer(currentPlayerId);
            if (player != null) {
                player.pause();
            }
        }
        updateNotification();
    }

    private void resumePlayback() {
        if (currentPlayerId >= 0) {
            ExoPlayer player = StreamPlayerManager.getInstance(this).getPlayer(currentPlayerId);
            if (player != null) {
                player.play();
            }
        }
        updateNotification();
    }

    private Notification buildNotification() {
        // Intent to open app
        Intent openIntent = getPackageManager().getLaunchIntentForPackage(getPackageName());
        PendingIntent openPendingIntent = PendingIntent.getActivity(
            this, 0, openIntent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
        );

        // Pause action
        Intent pauseIntent = new Intent(this, StreamPlaybackService.class);
        pauseIntent.setAction("PAUSE");
        PendingIntent pausePendingIntent = PendingIntent.getService(
            this, 1, pauseIntent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
        );

        // Stop action
        Intent stopIntent = new Intent(this, StreamPlaybackService.class);
        stopIntent.setAction("STOP");
        PendingIntent stopPendingIntent = PendingIntent.getService(
            this, 2, stopIntent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
        );

        boolean isPlaying = false;
        if (currentPlayerId >= 0) {
            ExoPlayer player = StreamPlayerManager.getInstance(this).getPlayer(currentPlayerId);
            if (player != null) {
                isPlaying = player.isPlaying();
            }
        }

        NotificationCompat.Builder builder = new NotificationCompat.Builder(this, CHANNEL_ID)
            .setContentTitle(currentTitle)
            .setContentText(isPlaying ? "Playing" : "Paused")
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setContentIntent(openPendingIntent)
            .setOngoing(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setVisibility(NotificationCompat.VISIBILITY_PUBLIC);

        // Add media control actions
        if (isPlaying) {
            builder.addAction(android.R.drawable.ic_media_pause, "Pause", pausePendingIntent);
        } else {
            Intent resumeIntent = new Intent(this, StreamPlaybackService.class);
            resumeIntent.setAction("RESUME");
            PendingIntent resumePendingIntent = PendingIntent.getService(
                this, 3, resumeIntent,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
            );
            builder.addAction(android.R.drawable.ic_media_play, "Play", resumePendingIntent);
        }
        builder.addAction(android.R.drawable.ic_menu_close_clear_cancel, "Stop", stopPendingIntent);

        // Use MediaStyle for lock screen controls
        builder.setStyle(new androidx.media.app.NotificationCompat.MediaStyle()
            .setShowActionsInCompactView(0, 1));

        return builder.build();
    }

    private void updateNotification() {
        NotificationManager nm = (NotificationManager) getSystemService(NOTIFICATION_SERVICE);
        if (nm != null) {
            nm.notify(NOTIFICATION_ID, buildNotification());
        }
    }

    private void createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationChannel channel = new NotificationChannel(
                CHANNEL_ID,
                "Stream Playback",
                NotificationManager.IMPORTANCE_LOW
            );
            channel.setDescription("Background audio playback for streams");
            channel.setLockscreenVisibility(Notification.VISIBILITY_PUBLIC);

            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null) {
                nm.createNotificationChannel(channel);
            }
        }
    }

    @Nullable
    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onDestroy() {
        if (mediaSession != null) {
            mediaSession.release();
            mediaSession = null;
        }
        super.onDestroy();
        Log.d(TAG, "Service destroyed");
    }
}
