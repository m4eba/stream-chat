package com.streamchat.app;

import android.graphics.SurfaceTexture;
import android.opengl.GLES11Ext;
import android.opengl.GLES20;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Surface;

import androidx.media3.exoplayer.ExoPlayer;

/**
 * Provides a SurfaceTexture for ExoPlayer to render video frames.
 * The texture can be shared with Qt's OpenGL context for rendering in QML.
 */
public class ExoTextureProvider implements SurfaceTexture.OnFrameAvailableListener {
    private static final String TAG = "ExoTextureProvider";

    private final int playerId;
    private int textureId = -1;
    private SurfaceTexture surfaceTexture;
    private Surface surface;
    private final Handler mainHandler;
    private volatile boolean frameAvailable = false;
    private volatile boolean glContextAttached = false;
    private final float[] transformMatrix = new float[16];

    // Native callback
    private static native void onFrameAvailable(int playerId);

    public ExoTextureProvider(int playerId) {
        this.playerId = playerId;
        this.mainHandler = new Handler(Looper.getMainLooper());
    }

    /**
     * Initialize with a texture ID created by Qt's OpenGL context.
     * MUST be called from the GL thread (Qt render thread).
     * @param externalTextureId The texture ID created by Qt
     */
    public void initWithTexture(int externalTextureId) {
        // If already initialized with this texture on GL context, skip
        if (surfaceTexture != null && textureId == externalTextureId && glContextAttached) {
            return;
        }

        // If we have a SurfaceTexture but need to attach to a new GL context
        if (surfaceTexture != null && !glContextAttached) {
            try {
                // Attach to the current GL context (Qt's render thread)
                surfaceTexture.attachToGLContext(externalTextureId);
                textureId = externalTextureId;
                glContextAttached = true;
                Log.d(TAG, "Attached SurfaceTexture to GL context with texture " + textureId + " for player " + playerId);
                return;
            } catch (Exception e) {
                Log.e(TAG, "Failed to attach to GL context: " + e.getMessage());
                // Fall through to recreate
            }
        }

        // Release old resources if replacing
        if (surfaceTexture != null) {
            Log.d(TAG, "Replacing texture " + textureId + " with " + externalTextureId + " for player " + playerId);
            if (surface != null) {
                surface.release();
                surface = null;
            }
            surfaceTexture.release();
            surfaceTexture = null;
            glContextAttached = false;
        }

        textureId = externalTextureId;

        // Create SurfaceTexture in detached mode (no GL context yet)
        // Use constructor with texName - this will bind to current GL context
        // Since this is called from Qt's render thread, we have the right context
        surfaceTexture = new SurfaceTexture(textureId);
        surfaceTexture.setOnFrameAvailableListener(this, mainHandler);
        glContextAttached = true;

        // Create Surface for ExoPlayer
        surface = new Surface(surfaceTexture);

        Log.d(TAG, "Initialized with external texture " + textureId + " on GL thread for player " + playerId);
    }

    /**
     * Initialize SurfaceTexture without GL context binding.
     * Call this from main thread, then call attachToGLContext() from render thread.
     */
    public void initDetached() {
        if (surfaceTexture != null) {
            return; // Already initialized
        }

        // Create SurfaceTexture in detached mode
        // Use texName=-1 to indicate no texture bound yet (will use attachToGLContext later)
        // Note: Using SurfaceTexture(false) for single-buffered mode seems to cause issues
        // Try using a dummy texture mode instead
        surfaceTexture = new SurfaceTexture(0); // Use 0 as placeholder texture
        try {
            // Immediately detach so we can reattach to Qt's GL context later
            surfaceTexture.detachFromGLContext();
            Log.d(TAG, "Created and detached SurfaceTexture for player " + playerId);
        } catch (Exception e) {
            Log.e(TAG, "Failed to detach SurfaceTexture: " + e.getMessage(), e);
        }

        surfaceTexture.setOnFrameAvailableListener(this, mainHandler);
        glContextAttached = false;

        // Create Surface for ExoPlayer
        surface = new Surface(surfaceTexture);

        Log.d(TAG, "Initialized detached SurfaceTexture for player " + playerId);
    }

    /**
     * Attach the SurfaceTexture to the current GL context.
     * MUST be called from the GL thread (Qt render thread).
     * If SurfaceTexture doesn't exist yet, creates it directly on the GL thread.
     * @param glTextureId The texture ID created on this GL context
     */
    public void attachToGLContext(int glTextureId) {
        // Check current EGL context
        android.opengl.EGLContext currentContext = android.opengl.EGL14.eglGetCurrentContext();
        Log.d(TAG, "attachToGLContext: EGL context = " + currentContext +
              ", EGL_NO_CONTEXT = " + android.opengl.EGL14.EGL_NO_CONTEXT +
              ", surfaceTexture=" + (surfaceTexture != null) + " for player " + playerId);

        // If no SurfaceTexture yet, create it directly on this GL thread
        if (surfaceTexture == null) {
            Log.d(TAG, "Creating SurfaceTexture directly on GL thread with texture " + glTextureId);

            // Create SurfaceTexture with the texture ID - this binds to current GL context
            surfaceTexture = new SurfaceTexture(glTextureId);

            // Set default buffer size to match typical video dimensions
            // This helps with buffer management
            surfaceTexture.setDefaultBufferSize(1920, 1080);

            surfaceTexture.setOnFrameAvailableListener(this, mainHandler);
            textureId = glTextureId;
            glContextAttached = true;

            // Create Surface for ExoPlayer
            surface = new Surface(surfaceTexture);

            Log.d(TAG, "Created SurfaceTexture on GL thread for player " + playerId);

            // Now attach this surface to the player on main thread
            mainHandler.post(() -> {
                onSurfaceCreated();
            });
            return;
        }

        if (glContextAttached) {
            if (textureId == glTextureId) {
                return; // Already attached with same texture
            }
            // Need to detach first
            try {
                surfaceTexture.detachFromGLContext();
                glContextAttached = false;
                Log.d(TAG, "Detached from previous GL context for player " + playerId);
            } catch (Exception e) {
                Log.e(TAG, "Failed to detach from GL context: " + e.getMessage(), e);
            }
        }

        try {
            surfaceTexture.attachToGLContext(glTextureId);
            textureId = glTextureId;
            glContextAttached = true;

            // Re-register the frame available listener after attach
            surfaceTexture.setOnFrameAvailableListener(this, mainHandler);

            Log.d(TAG, "Attached to GL context with texture " + textureId + " for player " + playerId +
                  ", frameAvailable=" + frameAvailable + ", frameCount=" + frameCount);
        } catch (Exception e) {
            Log.e(TAG, "Failed to attach to GL context: " + e.getMessage(), e);
        }
    }

    // Callback interface for when Surface is created on GL thread
    private SurfaceCreatedCallback surfaceCreatedCallback;

    public interface SurfaceCreatedCallback {
        void onSurfaceCreated(Surface surface);
    }

    public void setSurfaceCreatedCallback(SurfaceCreatedCallback callback) {
        this.surfaceCreatedCallback = callback;
    }

    private void onSurfaceCreated() {
        if (surfaceCreatedCallback != null && surface != null) {
            surfaceCreatedCallback.onSurfaceCreated(surface);
        }
    }

    /**
     * Initialize the texture on the GL thread (legacy method).
     * Must be called from a thread with an active OpenGL context.
     * @return the OpenGL texture ID
     */
    public int initTexture() {
        if (textureId != -1) {
            return textureId;
        }

        // Generate texture
        int[] textures = new int[1];
        GLES20.glGenTextures(1, textures, 0);
        textureId = textures[0];

        // Bind as external texture
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, textureId);
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR);
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR);
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE);
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE);

        // Create SurfaceTexture
        surfaceTexture = new SurfaceTexture(textureId);
        // Use mainHandler to ensure callbacks are delivered to the main thread
        surfaceTexture.setOnFrameAvailableListener(this, mainHandler);

        // Create Surface for ExoPlayer
        surface = new Surface(surfaceTexture);

        Log.d(TAG, "Created texture " + textureId + " for player " + playerId);
        return textureId;
    }

    /**
     * Get the texture ID (must call initTexture first)
     */
    public int getTextureId() {
        return textureId;
    }

    /**
     * Get the Surface for ExoPlayer to render to
     */
    public Surface getSurface() {
        return surface;
    }

    /**
     * Attach this texture provider to an ExoPlayer
     */
    public void attachToPlayer(ExoPlayer player) {
        if (surface != null) {
            player.setVideoSurface(surface);
            Log.d(TAG, "Attached surface to player " + playerId);
        }
    }

    private int updateCallCount = 0;

    /**
     * Update the texture with the latest frame.
     * Must be called from the GL thread when frameAvailable is true.
     */
    public void updateTexImage() {
        updateCallCount++;
        boolean wasAvailable = frameAvailable;

        // Always try to update the texture to ensure buffers are released back to MediaCodec
        if (surfaceTexture != null && glContextAttached) {
            try {
                // Check GL error before
                int glErrorBefore = GLES20.glGetError();

                surfaceTexture.updateTexImage();
                surfaceTexture.getTransformMatrix(transformMatrix);

                if (frameAvailable) {
                    successfulUpdates++;
                    frameAvailable = false;
                }

                // Check GL error after
                int glErrorAfter = GLES20.glGetError();

                if (successfulUpdates % 30 == 0 || glErrorBefore != GLES20.GL_NO_ERROR || glErrorAfter != GLES20.GL_NO_ERROR) {
                    Log.d(TAG, "updateTexImage SUCCESS #" + successfulUpdates +
                          " glErr before=" + glErrorBefore + " after=" + glErrorAfter + " for player " + playerId);
                }
            } catch (Exception e) {
                Log.e(TAG, "Error updating texture: " + e.getMessage(), e);
            }
        }

        if (updateCallCount % 60 == 0) {
            Log.d(TAG, "updateTexImage #" + updateCallCount + " wasAvailable=" + wasAvailable +
                  " successfulUpdates=" + successfulUpdates + " frameCount=" + frameCount + " for player " + playerId);
        }
    }

    private int successfulUpdates = 0;

    /**
     * Get the transform matrix for the texture
     */
    public float[] getTransformMatrix() {
        return transformMatrix;
    }

    /**
     * Check if a new frame is available
     */
    public boolean isFrameAvailable() {
        return frameAvailable;
    }

    private int frameCount = 0;

    private long lastFrameTime = 0;

    @Override
    public void onFrameAvailable(SurfaceTexture surfaceTexture) {
        long now = System.currentTimeMillis();
        long elapsed = lastFrameTime > 0 ? now - lastFrameTime : 0;
        lastFrameTime = now;

        frameAvailable = true;
        frameCount++;

        // Log first 10 frames, every 30th frame, or if there was a long gap
        if (frameCount <= 10 || frameCount % 30 == 0 || elapsed > 100) {
            Log.d(TAG, "onFrameAvailable #" + frameCount + " elapsed=" + elapsed + "ms glAttached=" + glContextAttached + " for player " + playerId);
        }

        // Notify native side that a new frame is available
        try {
            onFrameAvailable(playerId);
        } catch (Exception e) {
            Log.e(TAG, "Failed to call native onFrameAvailable: " + e.getMessage(), e);
        }
    }

    /**
     * Release resources
     */
    public void release() {
        if (surface != null) {
            surface.release();
            surface = null;
        }
        if (surfaceTexture != null) {
            surfaceTexture.release();
            surfaceTexture = null;
        }
        if (textureId != -1) {
            int[] textures = {textureId};
            GLES20.glDeleteTextures(1, textures, 0);
            textureId = -1;
        }
        Log.d(TAG, "Released texture provider for player " + playerId);
    }
}
