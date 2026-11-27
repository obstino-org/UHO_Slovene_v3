// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_podnapisi;

import android.app.Activity;
import android.app.Application;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.os.Build;
import android.os.Bundle;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import com.github.anrwatchdog.ANRWatchDog;

// Made with help of https://www.youtube.com/watch?v=FbpD5RZtbCc

public class App extends Application {
    public static final String CHANNEL_ID = "uhoServiceChannel";
    private static boolean appInForeground = false;

    @Override
    public void onCreate() {
        super.onCreate();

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
}
