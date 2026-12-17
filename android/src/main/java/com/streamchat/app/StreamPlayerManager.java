package com.streamchat.app;

import android.app.Activity;
import android.app.PendingIntent;
import android.app.PictureInPictureParams;
import android.app.RemoteAction;
import android.content.Context;
import android.content.Intent;
import android.graphics.PixelFormat;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;
import android.util.Rational;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.MotionEvent;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageButton;

import androidx.media3.ui.PlayerView;

import androidx.annotation.NonNull;
import androidx.annotation.OptIn;
import androidx.media3.common.MediaItem;
import androidx.media3.common.Player;
import androidx.media3.common.util.UnstableApi;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.hls.HlsMediaSource;
import androidx.media3.exoplayer.source.MediaSource;
import androidx.media3.datasource.DefaultHttpDataSource;
import androidx.media3.exoplayer.source.BehindLiveWindowException;
import androidx.media3.exoplayer.DefaultLoadControl;
import androidx.media3.exoplayer.DefaultLivePlaybackSpeedControl;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CountDownLatch;

/**
 * Manages multiple ExoPlayer instances for stream playback.
 * Supports PiP mode and floating overlay windows.
 */
@OptIn(markerClass = UnstableApi.class)
public class StreamPlayerManager {
    private static final String TAG = "StreamPlayerManager";
    private static StreamPlayerManager instance;

    private final Context context;
    private final Handler mainHandler;
    private final Map<Integer, PlayerInstance> players = new HashMap<>();
    private int nextPlayerId = 1;

    private WindowManager windowManager;
    private boolean overlayPermissionGranted = false;

    // Callbacks to C++
    private static native void onPlayerStateChanged(int playerId, int state);
    private static native void onPlayerError(int playerId, String error);
    private static native void onPlayerProgress(int playerId, long position, long duration);
    private static native void onFrameAvailable(int playerId);

    public static synchronized StreamPlayerManager getInstance(Context context) {
        if (instance == null) {
            instance = new StreamPlayerManager(context.getApplicationContext());
        }
        return instance;
    }

    private StreamPlayerManager(Context context) {
        this.context = context;
        this.mainHandler = new Handler(Looper.getMainLooper());
        this.windowManager = (WindowManager) context.getSystemService(Context.WINDOW_SERVICE);
        checkOverlayPermission();
    }

    /**
     * Check if a throwable is or was caused by BehindLiveWindowException
     */
    private static boolean isBehindLiveWindowException(Throwable e) {
        while (e != null) {
            if (e instanceof BehindLiveWindowException) {
                return true;
            }
            e = e.getCause();
        }
        return false;
    }

    /**
     * Create a new player instance
     * @return player ID
     */
    public int createPlayer() {
        final int playerId = nextPlayerId++;

        Runnable createRunnable = () -> {
            // Configure larger buffers for live streams
            DefaultLoadControl loadControl = new DefaultLoadControl.Builder()
                .setBufferDurationsMs(
                    30000,  // minBufferMs - 30 seconds
                    60000,  // maxBufferMs - 60 seconds
                    2500,   // bufferForPlaybackMs - 2.5 seconds before playback starts
                    5000    // bufferForPlaybackAfterRebufferMs - 5 seconds after rebuffer
                )
                .build();

            // Configure live playback to catch up faster when behind
            DefaultLivePlaybackSpeedControl liveControl = new DefaultLivePlaybackSpeedControl.Builder()
                .setFallbackMaxPlaybackSpeed(1.04f)  // Speed up to catch up
                .setFallbackMinPlaybackSpeed(0.96f)
                .setTargetLiveOffsetIncrementOnRebufferMs(500)
                .build();

            ExoPlayer player = new ExoPlayer.Builder(context)
                .setLoadControl(loadControl)
                .setLivePlaybackSpeedControl(liveControl)
                .build();
            PlayerInstance instance = new PlayerInstance(playerId, player);

            player.addListener(new Player.Listener() {
                @Override
                public void onPlaybackStateChanged(int playbackState) {
                    Log.d(TAG, "Player " + playerId + " state: " + playbackState);
                    StreamPlayerManager.onPlayerStateChanged(playerId, playbackState);
                }

                @Override
                public void onPlayerError(@NonNull androidx.media3.common.PlaybackException error) {
                    Throwable cause = error.getCause();

                    // Check if this is a BehindLiveWindowException - auto-recover by seeking to live edge
                    if (isBehindLiveWindowException(cause)) {
                        Log.w(TAG, "Player " + playerId + " fell behind live window, seeking to live edge");
                        PlayerInstance inst = players.get(playerId);
                        if (inst != null) {
                            inst.player.seekToDefaultPosition();
                            inst.player.prepare();
                            return;  // Don't report error, we recovered
                        }
                    }

                    String errorDetail = "Code: " + error.errorCode + " - " + error.getMessage();
                    if (cause != null) {
                        errorDetail += " | Cause: " + cause.getClass().getSimpleName() + ": " + cause.getMessage();
                    }
                    Log.e(TAG, "Player " + playerId + " error: " + errorDetail);
                    StreamPlayerManager.onPlayerError(playerId, errorDetail);
                }
            });

            players.put(playerId, instance);
            Log.d(TAG, "Created player " + playerId);
        };

        // Ensure player is created before returning
        if (Looper.myLooper() == Looper.getMainLooper()) {
            // Already on main thread, run directly
            createRunnable.run();
        } else {
            // Post to main thread and wait for completion
            CountDownLatch latch = new CountDownLatch(1);
            mainHandler.post(() -> {
                createRunnable.run();
                latch.countDown();
            });
            try {
                latch.await();
            } catch (InterruptedException e) {
                Log.e(TAG, "createPlayer interrupted", e);
            }
        }

        return playerId;
    }

    /**
     * Play an HLS stream
     * @param playerId player ID
     * @param url HLS manifest URL (.m3u8)
     * @param title stream title for notifications
     */
    public void play(int playerId, String url, String title) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance == null) {
                Log.e(TAG, "Player " + playerId + " not found");
                return;
            }

            Log.d(TAG, "Playing " + url + " on player " + playerId);

            // NOTE: Texture provider is created lazily when Qt's render thread calls
            // initPlayerTextureExternal(). This ensures the SurfaceTexture is created
            // on the GL thread with proper context binding.

            // If we already have a texture provider with a surface, reattach it
            if (instance.textureProvider != null && instance.textureProvider.getSurface() != null) {
                Log.d(TAG, "Reattaching existing texture surface for player " + playerId);
                instance.player.setVideoSurface(instance.textureProvider.getSurface());
            }

            // Create HLS media source
            DefaultHttpDataSource.Factory dataSourceFactory = new DefaultHttpDataSource.Factory()
                .setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36")
                .setAllowCrossProtocolRedirects(true);

            MediaSource mediaSource = new HlsMediaSource.Factory(dataSourceFactory)
                .createMediaSource(MediaItem.fromUri(Uri.parse(url)));

            instance.player.setMediaSource(mediaSource);
            instance.player.prepare();
            instance.player.play();
            instance.title = title;
        });
    }

    /**
     * Pause playback
     */
    public void pause(int playerId) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null) {
                instance.player.pause();
            }
        });
    }

    /**
     * Resume playback
     */
    public void resume(int playerId) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null) {
                instance.player.play();
            }
        });
    }

    /**
     * Stop playback (but keep player for reuse)
     */
    public void stop(int playerId) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null) {
                instance.player.stop();
                instance.player.clearMediaItems();
                Log.d(TAG, "Stopped player " + playerId + " (kept for reuse)");
            }
        });
    }

    /**
     * Destroy and release player completely
     */
    public void destroyPlayer(int playerId) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.remove(playerId);
            if (instance != null) {
                if (instance.floatingView != null) {
                    removeFloatingWindow(playerId);
                }
                if (instance.textureProvider != null) {
                    instance.textureProvider.release();
                }
                instance.player.stop();
                instance.player.release();
                Log.d(TAG, "Destroyed player " + playerId);
            }
        });
    }

    /**
     * Set player volume (0.0 to 1.0)
     */
    public void setVolume(int playerId, float volume) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null) {
                instance.player.setVolume(volume);
            }
        });
    }

    /**
     * Attach player to a SurfaceView for rendering
     */
    public void attachSurface(int playerId, SurfaceView surfaceView) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null) {
                instance.player.setVideoSurfaceView(surfaceView);
                instance.surfaceView = surfaceView;
            }
        });
    }

    /**
     * Enter Picture-in-Picture mode (native Android PiP)
     */
    public boolean enterPiP(Activity activity, int playerId) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            return false;
        }

        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            return false;
        }

        Rational aspectRatio = new Rational(16, 9);
        PictureInPictureParams.Builder builder = new PictureInPictureParams.Builder()
            .setAspectRatio(aspectRatio);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            builder.setAutoEnterEnabled(true);
            builder.setSeamlessResizeEnabled(true);
        }

        try {
            activity.enterPictureInPictureMode(builder.build());
            instance.inPiP = true;
            return true;
        } catch (Exception e) {
            Log.e(TAG, "Failed to enter PiP: " + e.getMessage());
            return false;
        }
    }

    /**
     * Create a floating overlay window for the player
     */
    public boolean createFloatingWindow(int playerId, int width, int height) {
        if (!overlayPermissionGranted) {
            Log.e(TAG, "Overlay permission not granted");
            return false;
        }

        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            return false;
        }

        mainHandler.post(() -> {
            // Create container with video and controls
            FrameLayout container = new FrameLayout(context);
            container.setBackgroundColor(0xFF000000);

            // Video surface
            SurfaceView surfaceView = new SurfaceView(context);
            container.addView(surfaceView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            ));

            // Close button overlay
            ImageButton closeButton = new ImageButton(context);
            closeButton.setImageResource(android.R.drawable.ic_menu_close_clear_cancel);
            closeButton.setBackgroundColor(0x80000000);
            closeButton.setOnClickListener(v -> removeFloatingWindow(playerId));

            FrameLayout.LayoutParams closeParams = new FrameLayout.LayoutParams(
                dpToPx(32), dpToPx(32)
            );
            closeParams.gravity = Gravity.TOP | Gravity.END;
            closeParams.setMargins(0, dpToPx(4), dpToPx(4), 0);
            container.addView(closeButton, closeParams);

            // Window params
            WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                width > 0 ? width : dpToPx(240),
                height > 0 ? height : dpToPx(135),
                WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                    WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT
            );
            params.gravity = Gravity.TOP | Gravity.START;
            params.x = dpToPx(16);
            params.y = dpToPx(100);

            // Make window draggable
            setupDragBehavior(container, params);

            try {
                windowManager.addView(container, params);
                instance.floatingView = container;
                instance.floatingParams = params;
                instance.player.setVideoSurfaceView(surfaceView);
                Log.d(TAG, "Created floating window for player " + playerId);
            } catch (Exception e) {
                Log.e(TAG, "Failed to create floating window: " + e.getMessage());
            }
        });

        return true;
    }

    /**
     * Remove floating window
     */
    public void removeFloatingWindow(int playerId) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null && instance.floatingView != null) {
                try {
                    windowManager.removeView(instance.floatingView);
                    instance.floatingView = null;
                    instance.floatingParams = null;
                    Log.d(TAG, "Removed floating window for player " + playerId);
                } catch (Exception e) {
                    Log.e(TAG, "Failed to remove floating window: " + e.getMessage());
                }
            }
        });
    }

    /**
     * Move floating window
     */
    public void moveFloatingWindow(int playerId, int x, int y) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null && instance.floatingView != null && instance.floatingParams != null) {
                instance.floatingParams.x = x;
                instance.floatingParams.y = y;
                try {
                    windowManager.updateViewLayout(instance.floatingView, instance.floatingParams);
                } catch (Exception e) {
                    Log.e(TAG, "Failed to move floating window: " + e.getMessage());
                }
            }
        });
    }

    /**
     * Resize floating window
     */
    public void resizeFloatingWindow(int playerId, int width, int height) {
        mainHandler.post(() -> {
            PlayerInstance instance = players.get(playerId);
            if (instance != null && instance.floatingView != null && instance.floatingParams != null) {
                instance.floatingParams.width = width;
                instance.floatingParams.height = height;
                try {
                    windowManager.updateViewLayout(instance.floatingView, instance.floatingParams);
                } catch (Exception e) {
                    Log.e(TAG, "Failed to resize floating window: " + e.getMessage());
                }
            }
        });
    }

    /**
     * Check if overlay permission is granted
     */
    public boolean hasOverlayPermission() {
        return Settings.canDrawOverlays(context);
    }

    /**
     * Request overlay permission
     */
    public void requestOverlayPermission(Activity activity) {
        if (!Settings.canDrawOverlays(context)) {
            Intent intent = new Intent(
                Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                Uri.parse("package:" + context.getPackageName())
            );
            activity.startActivityForResult(intent, 1234);
        }
    }

    /**
     * Start background audio service
     */
    public void startBackgroundAudio(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null) return;

        Intent serviceIntent = new Intent(context, StreamPlaybackService.class);
        serviceIntent.setAction("START");
        serviceIntent.putExtra("playerId", playerId);
        serviceIntent.putExtra("title", instance.title != null ? instance.title : "Stream");

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            context.startForegroundService(serviceIntent);
        } else {
            context.startService(serviceIntent);
        }
    }

    /**
     * Stop background audio service
     */
    public void stopBackgroundAudio() {
        Intent serviceIntent = new Intent(context, StreamPlaybackService.class);
        serviceIntent.setAction("STOP");
        context.startService(serviceIntent);
    }

    /**
     * Get player instance (for service)
     */
    public ExoPlayer getPlayer(int playerId) {
        PlayerInstance instance = players.get(playerId);
        return instance != null ? instance.player : null;
    }

    // Helper methods

    private void checkOverlayPermission() {
        overlayPermissionGranted = Settings.canDrawOverlays(context);
    }

    private void setupDragBehavior(View view, WindowManager.LayoutParams params) {
        final float[] initialTouch = new float[2];
        final int[] initialPosition = new int[2];

        view.setOnTouchListener((v, event) -> {
            switch (event.getAction()) {
                case MotionEvent.ACTION_DOWN:
                    initialTouch[0] = event.getRawX();
                    initialTouch[1] = event.getRawY();
                    initialPosition[0] = params.x;
                    initialPosition[1] = params.y;
                    return true;

                case MotionEvent.ACTION_MOVE:
                    params.x = initialPosition[0] + (int) (event.getRawX() - initialTouch[0]);
                    params.y = initialPosition[1] + (int) (event.getRawY() - initialTouch[1]);
                    try {
                        windowManager.updateViewLayout(view, params);
                    } catch (Exception e) {
                        // View may have been removed
                    }
                    return true;
            }
            return false;
        });
    }

    private int dpToPx(int dp) {
        float density = context.getResources().getDisplayMetrics().density;
        return Math.round(dp * density);
    }

    /**
     * Create an embedded PlayerView inside the app's window (no overlay permission needed)
     * @param activity The activity to add the view to
     * @param playerId Player ID
     * @param x X position in pixels
     * @param y Y position in pixels
     * @param width Width in pixels
     * @param height Height in pixels
     */
    public void createEmbeddedView(Activity activity, int playerId, int x, int y, int width, int height) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            Log.e(TAG, "Player " + playerId + " not found");
            return;
        }

        mainHandler.post(() -> {
            // Remove existing embedded view if any
            if (instance.embeddedView != null) {
                ViewGroup parent = (ViewGroup) instance.embeddedView.getParent();
                if (parent != null) {
                    parent.removeView(instance.embeddedView);
                }
            }

            // Create PlayerView (ExoPlayer's built-in video view)
            PlayerView playerView = new PlayerView(activity);
            playerView.setPlayer(instance.player);
            playerView.setUseController(false); // We handle controls in QML

            // Add to the activity's content view
            FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(width, height);
            params.leftMargin = x;
            params.topMargin = y;
            params.gravity = Gravity.TOP | Gravity.START;

            ViewGroup rootView = activity.findViewById(android.R.id.content);
            rootView.addView(playerView, params);

            instance.embeddedView = playerView;
            Log.d(TAG, "Created embedded PlayerView for player " + playerId + " at " + x + "," + y + " size " + width + "x" + height);
        });
    }

    /**
     * Update embedded view position and size
     */
    public void updateEmbeddedView(int playerId, int x, int y, int width, int height) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null || instance.embeddedView == null) {
            Log.d(TAG, "updateEmbeddedView: player " + playerId + " has no embedded view");
            return;
        }

        Log.d(TAG, "updateEmbeddedView: player " + playerId + " -> " + x + "," + y + " size " + width + "x" + height);

        mainHandler.post(() -> {
            FrameLayout.LayoutParams params = (FrameLayout.LayoutParams) instance.embeddedView.getLayoutParams();
            params.leftMargin = x;
            params.topMargin = y;
            params.width = width;
            params.height = height;
            instance.embeddedView.setLayoutParams(params);
            Log.d(TAG, "updateEmbeddedView: applied layout params");
        });
    }

    /**
     * Remove embedded view
     */
    public void removeEmbeddedView(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null || instance.embeddedView == null) {
            return;
        }

        mainHandler.post(() -> {
            ViewGroup parent = (ViewGroup) instance.embeddedView.getParent();
            if (parent != null) {
                parent.removeView(instance.embeddedView);
            }
            instance.embeddedView = null;
            Log.d(TAG, "Removed embedded view for player " + playerId);
        });
    }

    /**
     * Initialize OpenGL texture for a player.
     * Must be called from the GL thread.
     * @return texture ID or -1 on failure
     */
    public int initPlayerTexture(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            Log.e(TAG, "Player " + playerId + " not found for texture init");
            return -1;
        }

        if (instance.textureProvider == null) {
            instance.textureProvider = new ExoTextureProvider(playerId);
        }

        int textureId = instance.textureProvider.initTexture();

        // Attach surface to player on main thread
        final ExoTextureProvider provider = instance.textureProvider;
        final ExoPlayer player = instance.player;
        mainHandler.post(() -> {
            provider.attachToPlayer(player);
        });

        Log.d(TAG, "Initialized texture " + textureId + " for player " + playerId);
        return textureId;
    }

    /**
     * Initialize texture provider in detached mode (no GL context binding yet).
     * Call this when creating player, before playback starts.
     * The surface will be ready for ExoPlayer to render to.
     */
    public void initPlayerTextureDetached(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            Log.e(TAG, "Player " + playerId + " not found for detached texture init");
            return;
        }

        if (instance.textureProvider == null) {
            instance.textureProvider = new ExoTextureProvider(playerId);
            instance.textureProvider.initDetached();

            // Attach surface to player immediately so it can render frames
            instance.textureProvider.attachToPlayer(instance.player);
            Log.d(TAG, "Initialized detached texture provider for player " + playerId);
        }
    }

    /**
     * Attach texture to GL context. MUST be called from GL thread (Qt render thread).
     * Creates the SurfaceTexture directly on the GL thread for proper context binding.
     * @param playerId The player ID
     * @param textureId The texture ID created by Qt on its GL context
     */
    public void initPlayerTextureExternal(int playerId, int textureId) {
        PlayerInstance instance = players.get(playerId);
        if (instance == null) {
            Log.e(TAG, "Player " + playerId + " not found for external texture init");
            return;
        }

        // Create texture provider if needed
        if (instance.textureProvider == null) {
            instance.textureProvider = new ExoTextureProvider(playerId);

            // Set callback to attach surface to player when SurfaceTexture is created on GL thread
            final ExoPlayer player = instance.player;
            instance.textureProvider.setSurfaceCreatedCallback(surface -> {
                Log.d(TAG, "Surface created on GL thread, attaching to player " + playerId);
                player.setVideoSurface(surface);
            });

            Log.d(TAG, "Created texture provider for player " + playerId);
        }

        // Attach to GL context - this creates the SurfaceTexture on the GL thread
        // if it doesn't exist yet, ensuring proper GL context binding
        instance.textureProvider.attachToGLContext(textureId);

        Log.d(TAG, "Attached GL context with texture " + textureId + " for player " + playerId);
    }

    /**
     * Update the texture with the latest video frame.
     * Must be called from the GL thread.
     */
    public void updatePlayerTexture(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance != null && instance.textureProvider != null) {
            instance.textureProvider.updateTexImage();
        }
    }

    /**
     * Get the texture transform matrix.
     */
    public float[] getTextureTransformMatrix(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance != null && instance.textureProvider != null) {
            return instance.textureProvider.getTransformMatrix();
        }
        return null;
    }

    /**
     * Check if a new frame is available.
     */
    public boolean isFrameAvailable(int playerId) {
        PlayerInstance instance = players.get(playerId);
        if (instance != null && instance.textureProvider != null) {
            return instance.textureProvider.isFrameAvailable();
        }
        return false;
    }

    /**
     * Internal class to hold player state
     */
    private static class PlayerInstance {
        int id;
        ExoPlayer player;
        String title;
        SurfaceView surfaceView;
        View floatingView;
        View embeddedView;
        ExoTextureProvider textureProvider;
        WindowManager.LayoutParams floatingParams;
        boolean inPiP = false;

        PlayerInstance(int id, ExoPlayer player) {
            this.id = id;
            this.player = player;
        }
    }
}
