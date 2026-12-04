// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_izpis;

import static android.content.Context.AUDIO_SERVICE;
import static android.content.Context.MODE_PRIVATE;

import android.app.Application;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import androidx.annotation.NonNull;
import androidx.core.app.ActivityCompat;
import androidx.lifecycle.DefaultLifecycleObserver;
import androidx.lifecycle.Lifecycle;
import androidx.lifecycle.LifecycleOwner;
import androidx.lifecycle.ViewModel;

import com.google.android.play.core.assetpacks.AssetPackLocation;
import com.google.android.play.core.assetpacks.AssetPackManager;
import com.google.android.play.core.assetpacks.AssetPackManagerFactory;

import java.io.File;
import java.util.Arrays;
import java.util.Objects;

public class MainViewModel extends ViewModel {
    volatile Context context;
    volatile Application application;

    volatile Thread mainThread;
    volatile boolean mainThreadSleep = false;
    volatile MainCallback mainCallback;

    DefaultLifecycleObserver lifecycleObserver = new DefaultLifecycleObserver() {
        @Override
        public void onPause(@NonNull LifecycleOwner owner) {
            DefaultLifecycleObserver.super.onPause(owner);
            mainThreadSleep = true;
            nativePauseResumeASR(true);
            Log.i(App.TAG, "[lifecycleObserver::onPause] Putting main thread to sleep");
        }

        @Override
        public void onResume(@NonNull LifecycleOwner owner) {
            DefaultLifecycleObserver.super.onResume(owner);
            mainThreadSleep = false;
            nativePauseResumeASR(false);
            Log.i(App.TAG, "[lifecycleObserver::onResume] Resuming main thread functionality");
        }

        @Override
        public void onDestroy(@NonNull LifecycleOwner owner) {
            DefaultLifecycleObserver.super.onDestroy(owner);
            //Log.i(App.TAG, "lifecycleObserver calling nativeStopASR");
            //nativeStopASR();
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
        Log.i(App.TAG, "Starting main thread inside MainViewModel");
    }

    public MainViewModel() {
        super();
    }

    public void setContext(Context context) {
        this.context = context;
    }
    public void setApplication(Application application) { this.application = application; }
    public void initLifecycle(Lifecycle lifecycle) {
        lifecycle.addObserver(lifecycleObserver);
    }

    @Override
    protected void onCleared() {
        Log.i(App.TAG, "[onCleared] Stopping the application...");
        // When app is stopped
        super.onCleared();
        // clean up mainThread
        Thread t = mainThread;
        if(t != null) {
            Log.i(App.TAG, "calling mainThread.interrupt()");
            t.interrupt();
            try {
                t.join();
            } catch (InterruptedException e) {}
            mainThread = null;
        }

        // added this on 1.11.2026
        //nativePauseResumeASR(false);
        //nativeStopASR();    // test only (already in onDestroyed)

        Log.i(App.TAG, "Done!");
        App.viewModelFinished = true;
    }

    public interface MainCallback {
        void onReceiveMessage(int msg);
        void onNewText(String text);
    };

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
        }

        @Override
        public void run() {
            boolean hasError = false;
            boolean asrStarted = false;

            sendControlMessage(MainActivity.MSG_LOADING);

            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_AUDIO); //THREAD_PRIORITY_FOREGROUND);

            /*if (android.os.Build.VERSION.SDK_INT < android.os.Build.VERSION_CODES.Q) {
                cleanup();
                sendControlMessage(MainActivity.MSG_STARTERROR);
                return;
            }*/
            AudioRecord audioRecord = null;

            try {
                if (ActivityCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
                    // cleanup();
                    // sendControlMessage(MainActivity.MSG_STARTERROR);
                    hasError = true;
                    return;
                }

                AssetManager assetManager = ((App) application).getAssetManager();

                Log.i(App.TAG, String.format("assetManager is %s", (assetManager == null) ? "null" : "OK"));

                Log.i(App.TAG, "Starting...");

                // Record from microphone
                // (changed to UNPROCESSED/MIC on 22.3.2026 as VOICE_RECOGNITION's noise cancellation may cause words not to be picked up by relevant nearby speech sources such as radio or TV);
                // (alternatively you may try MediaRecorder.AudioSource.VOICE_RECOGNITION)
                int audioSource;
                AudioManager audioManager = (AudioManager) context.getSystemService(AUDIO_SERVICE);

                /*if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
                    String unprocessedProperty = audioManager.getProperty(AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED);
                    if ("true".equalsIgnoreCase(unprocessedProperty)) {
                        Log.i(App.TAG, "[mainThreadRunnable] choosing AudioSource.UNPROCESSED audio source");
                        audioSource = MediaRecorder.AudioSource.UNPROCESSED;
                    } else {
                        Log.i(App.TAG, "[mainThreadRunnable] choosing AudioSource.MIC audio source");
                        audioSource = MediaRecorder.AudioSource.MIC;
                    }
                } else {
                    audioSource = MediaRecorder.AudioSource.MIC;
                }*/
                audioSource = MediaRecorder.AudioSource.MIC;

                int sampleRate = 16000;
                int channelConfig = AudioFormat.CHANNEL_IN_MONO;
                int audioFormat = AudioFormat.ENCODING_PCM_FLOAT;
                int minBufferSize = 2 * AudioRecord.getMinBufferSize(sampleRate, channelConfig, audioFormat);
                int targetBufferSize = Math.max(8192 * Float.SIZE / Byte.SIZE, minBufferSize);  // at least half a second of audio

                try {
                    audioRecord = new AudioRecord(
                            audioSource,
                            sampleRate,
                            channelConfig,
                            audioFormat,
                            targetBufferSize);
                } catch (Exception e) {
                    Log.i(App.TAG, "Exception message: " + Objects.requireNonNull(e.getMessage()));
                    // cleanup();
                    // sendControlMessage(MainActivity.MSG_STARTERROR);
                    hasError = true;
                    return;
                }

                Log.i(App.TAG, "Calling startRecording");
                try {
                    audioRecord.startRecording();
                } catch (IllegalStateException e) {
                    Log.i(App.TAG, "Exception message: " + Objects.requireNonNull(e.getMessage()));
                    // cleanup();
                    // sendControlMessage(MainActivity.MSG_STARTERROR);
                    hasError = true;
                    return;
                }

                // Find out which language we're starting ASR for
                SharedPreferences preferences = context.getSharedPreferences(MainActivity.PREFS_NAME, MODE_PRIVATE);
                String assetName = preferences.getString("assetName", MainActivity.DEFAULT_CHOSEN_ASSET);
                MainActivity.LanguageInfo chosenLangInfo = MainActivity.langInfo.get(0);
                for (MainActivity.LanguageInfo langInfo : MainActivity.langInfo) {
                    if (langInfo.assetName.equals(assetName)) {
                        chosenLangInfo = langInfo;
                        break;
                    }
                }

                String fullAsrModelPath = "";
                String fullAsrVocabPath = "";
                String fullPncModelPath = "";
                String fullPncVocabPath = "";

                if (chosenLangInfo.installTime) {
                    fullAsrModelPath = chosenLangInfo.asrModelPath;
                    fullAsrVocabPath = chosenLangInfo.asrVocabPath;
                    if (chosenLangInfo.punctuate) {
                        fullPncModelPath = chosenLangInfo.pncModelPath;
                        fullPncVocabPath = chosenLangInfo.pncVocabPath;
                    }
                } else {
                    Context applicationContext = context.getApplicationContext();
                    AssetPackManager assetPackManager = AssetPackManagerFactory.getInstance(applicationContext);
                    AssetPackLocation location = assetPackManager.getPackLocation(chosenLangInfo.assetName);
                    if (location == null) {
                        // cleanup();
                        // sendControlMessage(MainActivity.MSG_STARTERROR);
                        hasError = true;
                        return;
                    }
                    String assetLocation = location.assetsPath();

                    {
                        File f = new File(assetLocation, chosenLangInfo.asrModelPath);
                        fullAsrModelPath = f.getAbsolutePath();
                    }

                    {
                        File f = new File(assetLocation, chosenLangInfo.asrVocabPath);
                        fullAsrVocabPath = f.getAbsolutePath();
                    }

                    if (chosenLangInfo.punctuate) {
                        File f = new File(assetLocation, chosenLangInfo.pncModelPath);
                        fullPncModelPath = f.getAbsolutePath();
                    }

                    if (chosenLangInfo.punctuate) {
                        File f = new File(assetLocation, chosenLangInfo.pncVocabPath);
                        fullPncVocabPath = f.getAbsolutePath();
                    }
                }

                boolean experimental = preferences.getBoolean("enableExperimental", false);
                Log.i(App.TAG, "experimental = " + experimental);

                // ASR start
                Log.i(App.TAG, "Calling nativeStartASR:" + "\n" + fullAsrModelPath + "\n" + fullAsrVocabPath + "\n" + fullPncModelPath + "\n" + fullPncVocabPath);
                nativeStartASR(
                        assetManager,
                        fullAsrModelPath,
                        fullAsrVocabPath,
                        fullPncModelPath,
                        fullPncVocabPath,
                        chosenLangInfo.installTime,
                        chosenLangInfo.isConformer,
                        chosenLangInfo.timeBias,
                        chosenLangInfo.unspacedText,
                        chosenLangInfo.punctuate,
                        chosenLangInfo.pncTokType.ordinal(),
                        chosenLangInfo.pncSymbols,
                        chosenLangInfo.pncUseCapitalLetters,
                        chosenLangInfo.suppressTokens,
                        experimental
                );
                asrStarted = true;

                while (true) {
                    if (nativeIsReadyASR()) {
                        Log.i(App.TAG, "Start!");
                        sendControlMessage(MainActivity.MSG_STARTED);
                        break;
                    }

                    Log.i(App.TAG, "waiting for nativeIsReadyASR");
                    try {
                        Thread.sleep(100);
                    } catch (InterruptedException e) {
                        // prevInterrupted = true;
                        // sendControlMessage(MainActivity.MSG_STARTERROR);
                        Thread.currentThread().interrupt();
                        break;
                    }

                    if (Thread.currentThread().isInterrupted()) {
                        Log.i(App.TAG, "special case thread interrupted, breaking");
                        break;
                    }
                }

                float[] buff = new float[800];

                while (!Thread.currentThread().isInterrupted()) {
                    if (mainThreadSleep) {
                        try {
                            Thread.sleep(500);
                        } catch (InterruptedException e) {
                            Log.i(App.TAG, "InterruptedException 1");
                            Thread.currentThread().interrupt();
                            break;
                        }
                        continue;
                    }

                    int numRead = audioRecord.read(buff, 0, buff.length, AudioRecord.READ_BLOCKING);
                    if (numRead < 0) {
                        break;  // exit loop and stop all
                    } else if (numRead == 0) {
                        try {
                            Thread.sleep(10);
                            continue;
                        } catch (InterruptedException e) {
                            Thread.currentThread().interrupt();
                            break;  // exit loop and stop all
                        }
                    }

                    float[] addBuff = buff;
                    if (numRead < buff.length)
                        addBuff = Arrays.copyOfRange(buff, 0, numRead);

                    nativeAddNewAudio(addBuff);

                    String nativeFullText = nativeGetNewText();

                    //if (!nativeFullText.isEmpty())
                    sendPrintoutMessage(nativeFullText);
                }
            } catch (Throwable t) {
                Log.e(App.TAG, "Unhandled exception in mainThreadRunnable", t);
                hasError = true;
            } finally {
                Log.i(App.TAG, "mainThreadRunnable stop & exit");
                // Cleanup and exit
                if (audioRecord != null) {
                    try { audioRecord.stop(); } catch (Exception ignored) {}
                    try { audioRecord.release(); } catch (Exception ignored) {}
                    audioRecord = null;
                }

                if(asrStarted)
                    try { nativeStopASR(); } catch (Exception ignored) { }

                cleanup();

                if(hasError)
                    sendControlMessage(MainActivity.MSG_STARTERROR);
            }
            //sendMainActivityBroadcastMessage(MainActivity.MSG_STOPPED);
        }
    };

    public boolean isTablet(Context context) {  // suggested by GPT
        return (context.getResources().getConfiguration().screenLayout
                & Configuration.SCREENLAYOUT_SIZE_MASK)
                >= Configuration.SCREENLAYOUT_SIZE_LARGE;
    }

    public native void nativeStartASR(AssetManager assetManager,
                                      String asrModelPath,
                                      String asrVocabPath,
                                      String pncModelPath,
                                      String pncVocabPath,
                                      boolean installTime,
                                      boolean isConformer,
                                      float timeBias,
                                      boolean unspacedText,
                                      boolean punctuate,
                                      int pncType,
                                      char[] pncSymbols,
                                      boolean pncUseCapitalLetters,
                                      boolean suppressTokens,
                                      boolean experimental
                                      );

    public native void nativePauseResumeASR(boolean pause);
    public native void nativeStopASR();

    public native void nativeAddNewAudio(float[] audio);
    public native String nativeGetNewText();
    public native float nativeGetTimeASR();
    public native boolean nativeIsReadyASR();
}
