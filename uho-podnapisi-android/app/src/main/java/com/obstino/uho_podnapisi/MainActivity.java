// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_podnapisi;

import static android.text.Html.FROM_HTML_MODE_COMPACT;

import androidx.activity.result.ActivityResult;
import androidx.activity.result.ActivityResultCallback;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;
import androidx.localbroadcastmanager.content.LocalBroadcastManager;

import android.Manifest;
import android.app.AlertDialog;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.text.Html;
import android.text.TextUtils;
import android.text.method.LinkMovementMethod;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.Button;

import android.media.projection.MediaProjectionManager;
import android.widget.TextView;
import android.widget.Toast;

import com.google.android.gms.tasks.OnCompleteListener;
import com.google.android.gms.tasks.Task;
import com.google.android.material.snackbar.Snackbar;
import com.google.android.play.core.review.ReviewException;
import com.google.android.play.core.review.ReviewInfo;
import com.google.android.play.core.review.ReviewManager;
import com.google.android.play.core.review.ReviewManagerFactory;
import com.google.android.play.core.review.model.ReviewErrorCode;
import com.obstino.uho_podnapisi.databinding.ActivityMainBinding;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;

public class MainActivity extends AppCompatActivity {

    private Handler mHandler = new Handler();

    static ActivityResult mediaProjectionResult;

    // Used to load the 'uho_podnapisi' library on application startup.
    static {
        System.loadLibrary("uho");
    }

    private ActivityMainBinding binding;
    final int REQUEST_PERMISSION_MICROPHONE = 100;
    final int REQUEST_PERMISSION_PROJECTION = 200;
    final int REQUEST_PERMISSION_ACCESSIBILITY = 300;
    final int REQUEST_PERMISSION_NOTIFICATIONS = 400;

    static final int REQUEST_CODE_SETTINGS = 400;
    static final int RESULT_EXIT = RESULT_FIRST_USER;

    static final String BROADCAST_EVENT_NAME = "MainActivityBroadcast";
    static final int MSG_STARTSTOP = 0;
    static final int MSG_GETSTARTSTATE = 1;
    static final int MSG_STOPPED = 2;
    static final int MSG_STARTED = 3;
    static final int MSG_STARTERROR = 4;
    static final int MSG_WAITSTART = 5;
    static final int MSG_CAN_OPENSETTINGS = 6;
    static final int MSG_CANT_OPENSETTINGS = 7;
    static final int MSG_CAN_INITSTART = 8;
    static final int MSG_CANT_INITSTART = 9;   // not in use
    static final int MSG_CAN_INITSTOP = 10;
    static final int MSG_FINISHED = 11;
    static final int MSG_FORCESTOP = 12;    // completely shutdown the accessibility service

    MediaProjectionManager mediaProjectionManager;

    Button buttonStart;
    SharedPreferences prefs;
    MyBroadcastReceiver myBroadcastReceiver = new MyBroadcastReceiver();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        if (!isTaskRoot()) {    // (source: https://stackoverflow.com/a/16447508)
            // Android launched another instance of the root activity into an existing task
            //  so just quietly finish and go away, dropping the user back into the activity
            //  at the top of the stack (ie: the last state of this task)
            finish();
            return;
        }

        prefs = getSharedPreferences("settings", MODE_PRIVATE);

        binding = ActivityMainBinding.inflate(getLayoutInflater());
        setContentView(binding.getRoot());

        ((TextView)findViewById(R.id.textview_privacy)).setMovementMethod(LinkMovementMethod.getInstance());

        buttonStart = findViewById(R.id.button_start);
        buttonStart.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View view) {
                onStartButtonPressed();
            }
        });

        Intent intent = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS);
        intent.setData(Uri.parse("package:" + getPackageName()));
        startActivity(intent);

        // "SETTINGS" button logic
        Button buttonSettings = findViewById(R.id.button_settings);
        buttonSettings.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View view) {
                /*if(!isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
                    myBroadcastReceiver.parseMessage(MSG_CAN_OPENSETTINGS);
                else
                    sendBroadcastMessage(MSG_CAN_OPENSETTINGS);*/
                Intent activityIntent = new Intent(MainActivity.this, SettingsActivity.class);
                startActivityForResult(activityIntent, REQUEST_CODE_SETTINGS);
            }
        });

        /*
        // "PRINTOUT" button logic
        Button buttonPrintout = findViewById(R.id.button_printout);
        buttonPrintout.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View view) {
                Intent intent = new Intent(MainActivity.this, PrintoutActivity.class);
                startActivity(intent);
            }
        });*/

        // Set donate button functionality
        findViewById(R.id.button_donate).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Uri uri = Uri.parse("https://www.obstino.org/uho_podnapisi/donate.php");
                Intent intent = new Intent(Intent.ACTION_VIEW, uri);
                startActivity(intent);
            }
        });

        notificationPermissionDialog();

        handleIntent(getIntent());
    }

    @Override
    protected void onResume() { // called after onCreate and also whenever activity resumed
        super.onResume();

        // code which basically updates Start/Stop button text
        if(!isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
            myBroadcastReceiver.parseMessage(MSG_STOPPED);
        else
            sendBroadcastMessage(MainActivity.MSG_GETSTARTSTATE);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        handleIntent(intent);
    }

    void notificationPermissionDialog() {
        //if(0==0)
        //    return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                /*
                AlertDialog.Builder builder = new AlertDialog.Builder(this);
                builder.setTitle("Prikaz gumba Zaženi/Ustavi");
                builder.setMessage("Želite gumb Zaženi/Ustavi v oknu z obvestili za hiter dostop do aplikacije? (priporočljivo DA)");
                builder.setPositiveButton("DA", new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int id) {
                    }
                });
                builder.setNeutralButton("Morda kasneje", new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int id) {

                    }
                });

                // Create the AlertDialog.
                AlertDialog dialog = builder.create();*/

                Snackbar mySnackbar = Snackbar.make(
                        findViewById(R.id.main_coord_view),
                        "Želite gumb Zaženi/Ustavi v oknu z obvestili?",
                        Snackbar.LENGTH_INDEFINITE);
                mySnackbar.setAction("DA", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, REQUEST_PERMISSION_NOTIFICATIONS);
                    }
                });
                mySnackbar.show();
            }
        }
    }

    void handleIntent(Intent intent) {
        if(intent == null || intent.getAction() == null)
            return;

        if("ACTION_SHOW_AND_START".equals(intent.getAction())) {
            Log.i("UHO1", "[MainActivity:handleIntent] ACTION_SHOW_AND_START. Calling onStartButtonPressed");
            mHandler.postDelayed(new Runnable() {
                @Override
                public void run() {
                    onStartButtonPressed();
                }}, 500);
        } else {
            Log.i("UHO1", "[MainActivity:handleIntent] End of handleIntent");
        }
    }

    @Override
    protected void onStart() {
        super.onStart();
        LocalBroadcastManager.getInstance(this).registerReceiver(myBroadcastReceiver,
                new IntentFilter(MainActivity.BROADCAST_EVENT_NAME));
    }

    @Override
    protected void onStop() {
        super.onStop();
        try {
        LocalBroadcastManager.getInstance(this).unregisterReceiver(myBroadcastReceiver);
        } catch (IllegalArgumentException e) {
            Log.i("UHO1", "[MainActivity] unregisterReceiver exception");
        }
    }

    void onStartButtonPressed() {
        if(!isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
            myBroadcastReceiver.parseMessage(MSG_CAN_INITSTART);
        else
            sendBroadcastMessage(MainActivity.MSG_CAN_INITSTART);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
    }

    /*
     ** Based on {@link com.android.settingslib.accessibility.AccessibilityUtils#getEnabledServicesFromSettings(Context,int)}
     ** @see <a href="https://github.com/android/platform_frameworks_base/blob/d48e0d44f6676de6fd54fd8a017332edd6a9f096/packages/SettingsLib/src/com/android/settingslib/accessibility/AccessibilityUtils.java#L55">AccessibilityUtils</a>
     */
    public static boolean isAccessibilityServiceEnabled(Context context, Class<?> accessibilityService) {
        ComponentName expectedComponentName = new ComponentName(context, accessibilityService);

        String enabledServicesSetting = Settings.Secure.getString(context.getContentResolver(),  Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES);
        if (enabledServicesSetting == null)
            return false;

        TextUtils.SimpleStringSplitter colonSplitter = new TextUtils.SimpleStringSplitter(':');
        colonSplitter.setString(enabledServicesSetting);

        while (colonSplitter.hasNext()) {
            String componentNameString = colonSplitter.next();
            ComponentName enabledService = ComponentName.unflattenFromString(componentNameString);

            if (enabledService != null && enabledService.equals(expectedComponentName))
                return true;
        }

        return false;
    }

    void showEnableAccessibilityService() {
        if(isAccessibilityServiceEnabled(getApplicationContext(), MainService.class)) {
            Log.i("UHO1", "Accessibility service already enabled");
            helperOnRequestPermissionsResult(REQUEST_PERMISSION_ACCESSIBILITY);
            return;
        }

        Log.i("UHO1", "Accessibility service not enabled. Opening settings");
        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO mora za svoje delovanje biti omogočena v nastavitvah za dostopnost.");
        dlgAlert.setTitle("UHO - dovoljenje (dostopnost)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                startActivityForResult(new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS), REQUEST_PERMISSION_ACCESSIBILITY);
            }
        });
        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) { }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    public void sendBroadcastMessage(int msg) {
        if(!isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
            return;

        //Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
        //serviceIntent.putExtra("msg", msg);
        //startForegroundService(serviceIntent);
        Intent intent = new Intent(MainService.BROADCAST_EVENT_NAME);
        intent.putExtra("msg", msg);
        //intent.setPackage(getPackageName());
        LocalBroadcastManager.getInstance(this).sendBroadcast(intent);
    }

    public class MyBroadcastReceiver extends BroadcastReceiver {
        final String stringStart = "Zaženi";
        final String stringStop = "Ustavi";

        @Override
        public void onReceive(Context context, Intent intent) {
            int msg = intent.getIntExtra("msg", -1);
            Log.i("UHO1", "parsing msg");
            parseMessage(msg);
            Log.i("UHO1", "parsed msg");
        }

        public void parseMessage(int msg) {
            switch(msg) {
                case MSG_STARTED:
                    buttonStart.setText(stringStop);
                    break;

                case MSG_FINISHED:  // triggered when it was started and then stopped
                    Log.i("UHO1", "MSG_FINISHED");
                    parseMessage(MSG_STOPPED);
                    conditionallyShowAppReviewDialog();
                    break;

                case MSG_STOPPED:   // triggered to signalize that it's not running
                    Log.i("UHO1", "MSG_STOPPED");
                    buttonStart.setText(stringStart);
                    break;

                case MSG_STARTERROR:
                    Log.i("UHO1", "Inside broadcast onReceive, got MSG_STARTERROR");
                    Toast.makeText(getApplicationContext(), "Napaka pri zagonu.", Toast.LENGTH_LONG).show();
                    buttonStart.setText(stringStart);
                    break;

                case MSG_WAITSTART:
                    Toast.makeText(getApplicationContext(), "Podprogram se zaganja, prosim počakajte.", Toast.LENGTH_SHORT).show();
                    buttonStart.setText(stringStart);
                    break;

                case MSG_CAN_INITSTART:
                    runSpeechRecognitionCheckPermissions();
                    break;

                case MSG_CAN_INITSTOP:
                    //Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
                    //serviceIntent.putExtra("msg", MSG_STARTSTOP);
                    //startForegroundService(serviceIntent);
                    sendBroadcastMessage(MSG_STARTSTOP);
                    break;

                /*case MSG_CAN_OPENSETTINGS:
                    Intent activityIntent = new Intent(MainActivity.this, SettingsActivity.class);
                    startActivity(activityIntent);
                    break;

                case MSG_CANT_OPENSETTINGS:
                    Toast.makeText(getApplicationContext(), "Za odpiranje nastavitev prvo ustavite izvajanje.", Toast.LENGTH_LONG).show();
                    break;
                 */
            }
        }
    };

    void conditionallyShowAppReviewDialog() {
        String MY_PREFS_NAME = "ReviewPrefs";

        int showFrequency = 5;

        SharedPreferences prefs;
        prefs = getSharedPreferences(MY_PREFS_NAME, MODE_PRIVATE);

        int runCount = prefs.getInt("runCount", 0);
        runCount++;

        SharedPreferences.Editor ed = prefs.edit();
        ed.putInt("runCount", runCount);
        ed.apply();

        if(runCount == 10) {
            AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(MainActivity.this);
            dlgAlert.setMessage(
                    Html.fromHtml(
                            "Pozdravljeni! :) Izgleda, da ste aplikacijo UHO uporabljali že večkrat.<br>" +
                                    "V svojem razpoložljivem času razvijam aplikacije in naprave za osebe s posebnimi potrebami.<br>" +
                                    "Zelo bi mi pomagali, če bi lahko moje delo podprli z <b>donacijo</b>, prav vsak prispevek je dobrodošel!<br><br>" +
                                    "Hvala, da uporabljate aplikacijo!<br>" +
                                    "Blaž Kovačič, avtor aplikacije UHO",
                            FROM_HTML_MODE_COMPACT
                    )
            );

            dlgAlert.setTitle("Sporočilo avtorja aplikacije");
            dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface dialog, int which) { }
            });
            dlgAlert.show();
            return;
        }

        if((runCount % showFrequency) == 0) {
            Log.i("UHO1", "Launching review dialog");
            ReviewManager manager = ReviewManagerFactory.create(this);

            Task<ReviewInfo> request = manager.requestReviewFlow();
            request.addOnCompleteListener(task -> {
                if (task.isSuccessful()) {
                    // We can get the ReviewInfo object
                    ReviewInfo reviewInfo = task.getResult();
                    Task<Void> flow = manager.launchReviewFlow(this, reviewInfo);
                    flow.addOnCompleteListener(new OnCompleteListener<Void>() {
                        @Override
                        public void onComplete(@NonNull Task<Void> task) {

                        }
                    });
                } else {
                    // There was some problem, log or handle the error code.
                    @ReviewErrorCode int reviewErrorCode = ((ReviewException) task.getException()).getErrorCode();
                }
            });
        }
    }

    void helperOnRequestPermissionsResult(int requestCode) {
        switch (requestCode) { // this is the first we grant
            case REQUEST_PERMISSION_ACCESSIBILITY:
                if(isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
                    showEnableMicrophone();
                break;
            /*case REQUEST_PERMISSION_OVERLAY:
                if(hasOverlayPermission()) {
                    // This gets called after (first) permission for overlay drawing is accepted

                    //boolean useMic = prefs.getBoolean("useMicrophone", SettingsActivity.defaultUseMicrophone);
                    //if (useMic)
                    //    showEnableMicrophone();
                    //else
                    //    showEnableMediaProjection();
                    showEnableMicrophone();
                }
                break;*/
            case REQUEST_PERMISSION_MICROPHONE:
                showEnableMediaProjection();
                //runSpeechRecognition();
                break;
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        super.onActivityResult(requestCode, resultCode, data);

        if(requestCode == REQUEST_CODE_SETTINGS && resultCode == RESULT_EXIT) {
            finishAndRemoveTask();  //finish();
            return;
        }

        helperOnRequestPermissionsResult(requestCode);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions, @NonNull int[] grantResults) {
        // this callback gets called after requesting microphone permission
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        Log.i("UHO1", String.format("Inside onRequestPermissionsResult with code %d", requestCode));

        if(grantResults[0] == PackageManager.PERMISSION_GRANTED)
            helperOnRequestPermissionsResult(requestCode);
    }

    public static boolean isHuaweiDevice() {    // (check by gpt)
        return Build.BRAND.equalsIgnoreCase("Huawei") ||
                Build.BRAND.equalsIgnoreCase("Honor"); // Honor is a Huawei sub-brand
    }

    boolean hasOverlayPermission() {
        return Settings.canDrawOverlays(this);
    }

    /*void showEnableOverlay() {
        if (hasOverlayPermission()) {
            Log.i("UHO1", "Already have overlay permission.");
            helperOnRequestPermissionsResult(REQUEST_PERMISSION_OVERLAY);
            return;
        }

        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO za prikaz okna s podnapisi potrebuje vaše dovoljenje (pojavitev na vrhu).");
        dlgAlert.setTitle("UHO - dovoljenje (izpis podnapisov)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                Log.i("UHO1", "Requesting overlay permission");
                if(isHuaweiDevice()) {
                    Log.i("UHO1", "(Huawei fallback)");
                    Intent intent = new Intent();
                    intent.setAction(Settings.ACTION_APPLICATION_DETAILS_SETTINGS);
                    intent.setData(Uri.parse("package:" + getPackageName()));
                    startActivityForResult(intent, REQUEST_PERMISSION_OVERLAY);
                } else {
                    Intent intent = new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION);
                    intent.setData(Uri.parse("package:$packageName"));
                    startActivityForResult(intent, REQUEST_PERMISSION_OVERLAY);
                }
            }
        });

        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) { }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }*/

    boolean hasMicrophonePermission() {
        if(ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            Log.i("UHO1", "Microphone permission already granted");
            return true;
        }

        return false;
    }

    void showEnableMicrophone() {
        if(hasMicrophonePermission()) {
            Log.i("UHO1", "Already have microphone permission");
            helperOnRequestPermissionsResult(REQUEST_PERMISSION_MICROPHONE);
            return;
        }

        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO za zajem zvoka iz mikrofona potrebuje vaše dovoljenje.");
        dlgAlert.setTitle("UHO - dovoljenje (mikrofon)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                Log.i("UHO1", "Requesting record audio permission");
                String[] permissions = {
                        Manifest.permission.RECORD_AUDIO
                };
                ActivityCompat.requestPermissions(MainActivity.this, permissions, REQUEST_PERMISSION_MICROPHONE);
            }
        });

        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) { }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    ActivityResultLauncher<Intent> mediaProjectionLauncher = registerForActivityResult(new ActivityResultContracts.StartActivityForResult(),
            new ActivityResultCallback<ActivityResult>() {
                @Override
                public void onActivityResult(ActivityResult result) {
                    mediaProjectionResult = result;

                    mHandler.postDelayed(new Runnable() {
                        @Override
                        public void run() {
                            Log.i("UHO1", "454545");
                            int resultCode = result.getResultCode();
                            if(resultCode != RESULT_OK)
                                return;

                            Log.i("UHO1", "55555");
                            runSpeechRecognition(result);
                            Log.i("UHO1", "66666");
                            //Intent resultIntent = result.getData();
                            //int resultCode = result.getResultCode();
                            //mediaProjection = mediaProjectionManager.getMediaProjection(resultCode, resultIntent);
                            //Log.i("UHO1", "Got MediaProjection token. Running speech recognition.");
                        }
                    }, 500);
                }
            }
    );

    void showEnableMediaProjection() {
        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO za zajem zvoka drugih aplikacij potrebuje vaše dovoljenje.");
        dlgAlert.setTitle("UHO - dovoljenje (zvok)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                Log.i("UHO1", "11111");
                mediaProjectionManager = getSystemService(MediaProjectionManager.class);
                Log.i("UHO1", "22222");
                Intent captureIntent = mediaProjectionManager.createScreenCaptureIntent();
                Log.i("UHO1", "33333");
                mediaProjectionLauncher.launch(captureIntent);
                Log.i("UHO1", "44444");
            }
        });

        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) { }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    /*void setMediaProjectionAndRunService() {
        Log.i("UHO1", "Pridobivam mediaProjection");
        Intent resultIntent = mediaProjectionResult.getData();
        int resultCode = mediaProjectionResult.getResultCode();
        mediaProjection = mediaProjectionManager.getMediaProjection(resultCode, resultIntent);

        //Log.i("UHO1", "Pridobil MediaProjection token. Nastavljam.");
        //MainService.serviceInstance.mediaProjection = mediaProjection;
        //MainService.serviceInstance.soundSource = SoundSource.startstream;

        Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
        serviceIntent.putExtra("code", resultCode);
        startForegroundService(serviceIntent);
        Log.i("UHO1", "(Znova?) zagnal foreground service");
        buttonStart.setText("Ustavi");
    }*/

    void runSpeechRecognition(ActivityResult result) {
        /*if(MainService.serviceInstance == null) {
            Log.i(UHO1", "Service hasn't been started yet. Calling startForegroundService and waiting for broadcast");
            Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
            startForegroundService(serviceIntent);
        } else {
            setMediaProjectionAndRunService();
        }*/

        Intent resultData = result.getData();
        int resultCode = result.getResultCode();

        Intent serviceIntent = new Intent(MainService.BROADCAST_EVENT_NAME); //new Intent(getApplicationContext(), MainService.class);
        serviceIntent.putExtra("msg", MSG_STARTSTOP);
        serviceIntent.putExtra("code", resultCode);
        serviceIntent.putExtra("data", resultData);
        serviceIntent.setPackage(getPackageName());
        LocalBroadcastManager.getInstance(this).sendBroadcast(serviceIntent);
        //startForegroundService(serviceIntent);
        Log.i("UHO1", "Zagnal foreground service");
    }

    void showEnableAll() {
        //showEnableOverlay();
        showEnableAccessibilityService();
    }

    void runSpeechRecognitionCheckPermissions() {
        showEnableAll();
    }
}
