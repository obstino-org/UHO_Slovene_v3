// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_izpis;

import static android.content.Context.AUDIO_SERVICE;
import static androidx.core.content.ContextCompat.getSystemService;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioPlaybackCaptureConfiguration;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import android.util.Log;
import android.util.TypedValue;
import android.view.View;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.core.app.ActivityCompat;
import androidx.lifecycle.DefaultLifecycleObserver;
import androidx.lifecycle.Lifecycle;
import androidx.lifecycle.LifecycleObserver;
import androidx.lifecycle.LifecycleOwner;
import androidx.lifecycle.ViewModel;

import java.util.Arrays;
import java.util.Objects;
import java.util.concurrent.CountDownLatch;

public class MainViewModel extends ViewModel {
    Context context;

    Handler mHandler = new Handler(Looper.getMainLooper());

    Thread mainThread;
    boolean mainThreadStopSignal = false;
    int handlerQueueCount = 0;

    boolean mainThreadSleep = false;

    SharedPreferences prefs;
    //PowerManager.WakeLock wakeLock;

    DefaultLifecycleObserver lifecycleObserver = new DefaultLifecycleObserver() {
        @Override
        public void onPause(@NonNull LifecycleOwner owner) {
            DefaultLifecycleObserver.super.onPause(owner);
            mainThreadSleep = true;
            nativePauseResumeASR(true);
            Log.i("UHO1", "Putting main thread to sleep");
        }

        @Override
        public void onResume(@NonNull LifecycleOwner owner) {
            DefaultLifecycleObserver.super.onResume(owner);
            mainThreadSleep = false;
            nativePauseResumeASR(false);
            Log.i("UHO1", "Resuming main thread functionality");
        }
    };

    boolean mainThreadRunning() {
        return (mainThread != null);
    }

    public void start() {
        if(mainThreadRunning())
            return;

        mainThread = new Thread(mainThreadRunnable);
        mainThread.start();
        Log.i("UHO2", "Starting main thread inside MainViewModel");
    }

    public MainViewModel() {
        super();
    }

    public void setContext(Context context) {
        this.context = context;
    }

    public void initLifecycle(Lifecycle lifecycle) {
        lifecycle.addObserver(lifecycleObserver);
    }

    @Override
    protected void onCleared() {
        Log.i("UHO1", "Stopping the application...");
        // When app is stopped
        super.onCleared();
        // clean up mainThread
        while(mainThread != null) {
            mainThreadStopSignal = true;

            try {
                Thread.sleep(200);
            } catch (InterruptedException e) {
                throw new RuntimeException(e);
            }
        }

        Log.i("UHO1", "Done!");
    }

    public interface MainCallback {
        void onReceiveMessage(int msg);
        void onNewText(String text);
    };

    MainCallback mainCallback;

    void setMainCallback(MainCallback callback) {
        mainCallback = callback;
    }

    void sendControlMessage(int m) {
        if(mainCallback != null)
            mainCallback.onReceiveMessage(m);
    }

    void sendPrintoutMessage(String message) {
        if(mainCallback != null)
            mainCallback.onNewText(message);
    }

    Runnable mainThreadRunnable = new Runnable() {
        void cleanup() {
            mainThread = null;
            mainThreadStopSignal = false;
            //sendControlMessage(MainActivity.MSG_STOPPED);
        }

        @Override
        public void run() {
            sendControlMessage(MainActivity.MSG_LOADING);

            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_AUDIO); //THREAD_PRIORITY_FOREGROUND);

            /*if (android.os.Build.VERSION.SDK_INT < android.os.Build.VERSION_CODES.Q) {
                cleanup();
                sendControlMessage(MainActivity.MSG_STARTERROR);
                return;
            }*/

            if (ActivityCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
                cleanup();
                sendControlMessage(MainActivity.MSG_STARTERROR);
                return;
            }

            AssetManager assetManager = context.getResources().getAssets();

            Log.i("UHO2", String.format("assetManager is %s", (assetManager==null)?"null":"OK"));
            
            Log.i("UHO2", "Starting...");
            AudioRecord audioRecord;

            // Record from microphone
            // (changed to UNPROCESSED/MIC on 22.3.2026 as VOICE_RECOGNITION's noise cancellation may cause words not to be picked up by relevant nearby speech sources such as radio or TV);
            // (alternatively you may try MediaRecorder.AudioSource.VOICE_RECOGNITION)
            int audioSource;
            AudioManager audioManager = (AudioManager)context.getSystemService(AUDIO_SERVICE);
            String unprocessedProperty = audioManager.getProperty(AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED);
            if (AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED.equals(unprocessedProperty)) {
                audioSource = MediaRecorder.AudioSource.UNPROCESSED;
            } else {
                audioSource = MediaRecorder.AudioSource.MIC;
            }

            audioRecord = new AudioRecord(
                    audioSource,
                    16000,
                    AudioFormat.CHANNEL_IN_MONO,
                    AudioFormat.ENCODING_PCM_FLOAT,
                    8000 * Float.BYTES);

            Log.i("UHO2", "Calling startRecording");
            try {
                audioRecord.startRecording();
            } catch (IllegalStateException e) {
                Log.i("UHO2", "Exception message: " + Objects.requireNonNull(e.getMessage()));
                cleanup();
                sendControlMessage(MainActivity.MSG_STARTERROR);
                return;
            }

            // ASR start
            Log.i("UHO2", "Calling nativeStartASR");
            nativeStartASR(assetManager);
            Log.i("UHO2", "Start!");
            sendControlMessage(MainActivity.MSG_STARTED);

            while (!mainThreadStopSignal) {
                if(mainThreadSleep) {
                    try {
                        Thread.sleep(500);
                    } catch (InterruptedException e) {
                        throw new RuntimeException(e);
                    }
                    continue;
                }

                float[] buff = new float[800];
                int numRead = audioRecord.read(buff, 0, buff.length, AudioRecord.READ_BLOCKING);

                float[] addBuff = buff;
                if (numRead < buff.length)
                    addBuff = Arrays.copyOfRange(buff, 0, numRead);

                nativeAddNewAudio(addBuff);

                String nativeFullText = nativeGetNewText();

                if (!nativeFullText.isEmpty())
                    sendPrintoutMessage(nativeFullText);
            }

            // Cleanup and exit
            audioRecord.stop();
            nativeStopASR();

            cleanup();
            //sendMainActivityBroadcastMessage(MainActivity.MSG_STOPPED);
        }
    };

    public boolean isTablet(Context context) {  // suggested by GPT
        return (context.getResources().getConfiguration().screenLayout
                & Configuration.SCREENLAYOUT_SIZE_MASK)
                >= Configuration.SCREENLAYOUT_SIZE_LARGE;
    }

    public native void nativeStartASR(AssetManager assetManager);
    public native void nativePauseResumeASR(boolean pause);
    public native void nativeStopASR();

    public native void nativeAddNewAudio(float[] audio);
    public native String nativeGetNewText();
    public native float nativeGetTimeASR();
}
