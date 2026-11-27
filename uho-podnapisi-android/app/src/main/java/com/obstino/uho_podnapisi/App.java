// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_podnapisi;

import android.app.Activity;
import android.app.Application;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import com.github.anrwatchdog.ANRWatchDog;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;

public class App extends Application {
    public static final String CHANNEL_ID = "uhoPodnapisiServiceChannel";
    public static final String TAG = "UHO_Podnapisi";
    volatile private static boolean appInForeground = false;

    volatile private AssetManager globalAssetManager;
    // volatile static public boolean downloaderJustFinished = false;

    // service running state and last timestamp heartbeat
    volatile static public AtomicBoolean serviceRunning = new AtomicBoolean(false);
    volatile static public AtomicLong heartbeat = new AtomicLong(0);

    // Used to load the 'uho' library on application startup.
    static {
        System.loadLibrary("uho");
    }

    @Override
    public void onCreate() {
        super.onCreate();

        globalAssetManager = getApplicationContext().getResources().getAssets();
        new ANRWatchDog().start();

        createNotificationChannel();

        registerActivityLifecycleCallbacks(new ActivityLifecycleCallbacks() {
            @Override
            public void onActivityCreated(@NonNull Activity activity, @Nullable Bundle savedInstanceState) {}
            @Override
            public void onActivityDestroyed(@NonNull Activity activity) {}
            @Override
            public void onActivityPaused(@NonNull Activity activity) {
                appInForeground = false;
            }
            @Override
            public void onActivityResumed(@NonNull Activity activity) {
                appInForeground = true;
            }
            @Override
            public void onActivitySaveInstanceState(@NonNull Activity activity, @NonNull Bundle outState) {}
            @Override
            public void onActivityStarted(@NonNull Activity activity) {}
            @Override
            public void onActivityStopped(@NonNull Activity activity) {}
        });
        //new ANRWatchDog().start();
    }

    public static boolean isAppInForeground() {
        return appInForeground;
    }

    // Made with help of https://www.youtube.com/watch?v=FbpD5RZtbCc
    private void createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {   // do if check eventhough we're always >= Oreo
            NotificationChannel serviceChannel = new NotificationChannel(
                    CHANNEL_ID,
                    "UHO Service Channel",
                    NotificationManager.IMPORTANCE_HIGH
            );

            NotificationManager manager = getSystemService(NotificationManager.class);
            manager.createNotificationChannel(serviceChannel);
        }
    }

    public AssetManager getAssetManager() {
        return globalAssetManager;
    }
}
