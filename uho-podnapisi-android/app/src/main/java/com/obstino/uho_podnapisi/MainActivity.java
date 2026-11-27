// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_podnapisi;

import static android.text.Html.FROM_HTML_MODE_COMPACT;
import static android.text.Html.FROM_HTML_MODE_LEGACY;

import androidx.activity.result.ActivityResult;
import androidx.activity.result.ActivityResultCallback;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.widget.ListPopupWindow;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;
import androidx.core.text.HtmlCompat;
import androidx.lifecycle.Lifecycle;
import androidx.lifecycle.LiveData;
import androidx.lifecycle.Observer;
import androidx.localbroadcastmanager.content.LocalBroadcastManager;
import androidx.appcompat.app.AlertDialog;

import android.Manifest;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.provider.Settings;
import android.text.Html;
import android.text.Spanned;
import android.text.TextUtils;
import android.text.method.LinkMovementMethod;
import android.util.Log;
import android.util.TypedValue;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.AutoCompleteTextView;
import android.widget.Button;

import android.media.projection.MediaProjectionManager;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.Filter;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.widget.Toast;

import com.google.android.gms.tasks.OnCanceledListener;
import com.google.android.gms.tasks.OnCompleteListener;
import com.google.android.gms.tasks.OnFailureListener;
import com.google.android.gms.tasks.Task;
import com.google.android.material.snackbar.Snackbar;
import com.google.android.play.core.assetpacks.AssetPackLocation;
import com.google.android.play.core.assetpacks.AssetPackManager;
import com.google.android.play.core.assetpacks.AssetPackManagerFactory;
import com.google.android.play.core.review.ReviewException;
import com.google.android.play.core.review.ReviewInfo;
import com.google.android.play.core.review.ReviewManager;
import com.google.android.play.core.review.ReviewManagerFactory;
import com.google.android.play.core.review.model.ReviewErrorCode;
import com.google.common.util.concurrent.ListenableFuture;
import com.obstino.uho_podnapisi.databinding.ActivityMainBinding;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;
import java.lang.ref.WeakReference;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutionException;

public class MainActivity extends AppCompatActivity {

    static enum TokenizerType {
        none,
        RoBERTa,
        BERT,
    };

    static class LanguageInfo {
        String dropdownText;
        String assetName;
        String asrModelPath;
        String asrVocabPath;
        String pncModelPath;
        String pncVocabPath;
        boolean installTime;
        boolean isConformer;
        float timeBias;
        boolean unspacedText;   // refers to model type, e.g. if its char-based model, such as the ja_en model
        boolean punctuate;
        TokenizerType pncTokType;
        char[] pncSymbols;
        boolean pncUseCapitalLetters;
        boolean suppressTokens;
        boolean enableWordWrap;    // normally set true (e.g. English model), otherwise breaks line "mid-word" when printing >=2 lines of captions (ok for languages with no space symbols such as Chinese)

        LanguageInfo(
                String dropdownText,
                String assetName,
                String asrModelPath,
                String asrVocabPath,
                String pncModelPath,
                String pncVocabPath,
                boolean installTime,
                boolean isConformer,
                float timeBias,
                boolean unspacedText,
                boolean punctuate,
                TokenizerType pncTokType,
                char[] pncSymbols,
                boolean pncUseCapitalLetters,
                boolean suppressTokens,
                boolean enableWordWrap
        )
        {
            this.dropdownText = dropdownText;
            this.assetName = assetName;
            this.asrModelPath = asrModelPath;
            this.asrVocabPath = asrVocabPath;
            this.pncModelPath = pncModelPath;
            this.pncVocabPath = pncVocabPath;
            this.installTime = installTime;
            this.isConformer = isConformer;
            this.timeBias = timeBias;
            this.unspacedText = unspacedText;
            this.punctuate = punctuate;
            this.pncTokType = pncTokType;
            this.pncSymbols = pncSymbols;
            this.pncUseCapitalLetters = pncUseCapitalLetters;
            this.suppressTokens = suppressTokens;
            this.enableWordWrap = enableWordWrap;
        }
    };

    static List<LanguageInfo> langInfo = List.of(
            new LanguageInfo("Slovenian (sl-SI)", "my_ai_pack", "v2.onnx", "tokens.txt", "nlp_tc_pc.int8.onnx", "sloberta_vocab.txt", true, true, 0f, false, true, TokenizerType.RoBERTa, new char[] {'\0', '!', ',', '.', '?'}, true, true, true)
    );

    SharedPreferences prefs;
    static String PREFS_NAME = "PREFS_UHO_Podnapisi";
    static String DEFAULT_CHOSEN_ASSET = "my_ai_pack";

    private Handler mHandler = new Handler();

    boolean shouldExitActivity = false;

    static ActivityResult mediaProjectionResult;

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
    static final int MSG_CELLULAR_DIALOG = 13;

    final String stringStart = "Zaženi";
    final String stringStop = "Ustavi";

    boolean requestingAllPermissions = false;

    MediaProjectionManager mediaProjectionManager;

    Button buttonStart;
    Button buttonSettings;

    MyBroadcastReceiver myBroadcastReceiver;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        Log.i(App.TAG, "onCreate");

        if (!isTaskRoot()) {    // (source: https://stackoverflow.com/a/16447508)
            // Android launched another instance of the root activity into an existing task
            //  so just quietly finish and go away, dropping the user back into the activity
            //  at the top of the stack (ie: the last state of this task)
            finish();
            return;
        }

        myBroadcastReceiver = new MyBroadcastReceiver(this);
        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);

        binding = ActivityMainBinding.inflate(getLayoutInflater());
        setContentView(binding.getRoot());

        // by default enable speaker change detection + Punctuation and Capitalization
        // (editing shared preferences for MainService.java code portability between UHO Global and UHO Slovene)
        if(!prefs.getBoolean("enableExperimental", false)) {
            SharedPreferences.Editor ed = prefs.edit();
            ed.putBoolean("enableExperimental", true);
            ed.apply();
        }

        buttonStart = findViewById(R.id.button_start);
        buttonSettings = findViewById(R.id.button_settings);

        // set language selection
        //ArrayAdapter<String> arr;
        ((TextView)findViewById(R.id.textview_privacy)).setMovementMethod(LinkMovementMethod.getInstance());

        buttonStart.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View view) {
                onStartButtonPressed();
            }
        });

        /*PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
        if (!pm.isIgnoringBatteryOptimizations(getPackageName())) {
            Intent intent = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS);
            intent.setData(Uri.parse("package:" + getPackageName()));
            startActivity(intent);
        }*/

        // "SETTINGS" button logic
        buttonSettings.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View view) {
                Intent activityIntent = new Intent(MainActivity.this, SettingsActivity.class);
                startActivityForResult(activityIntent, REQUEST_CODE_SETTINGS);
            }
        });

        // Set donate button functionality
        findViewById(R.id.button_donate).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Uri uri = Uri.parse(getString(R.string.donate));
                Intent intent = new Intent(Intent.ACTION_VIEW, uri);
                startActivity(intent);
            }
        });

        notificationPermissionDialog();
        handleIntent(getIntent());
    }

    @Override
    protected void onPause() {
        super.onPause();
        Log.i(App.TAG, "onPause");
    }

    @Override
    protected void onResume() { // called after onCreate and also whenever activity resumed
        super.onResume();

        Log.i(App.TAG, "onResume");

        if(shouldExitActivity) {
            shouldExitActivity = false;
            finishAndRemoveTask();  //finish();
            mHandler.postDelayed(new Runnable() {
                @Override
                public void run() {
                    System.exit(0);
                }
            }, 1000);
            return;
        }

        if(!requestingAllPermissions) {
            Log.i(App.TAG, "[onResume] requestingAllPermissions is false");
            // code which basically updates Start/Stop button text
            if (!isAccessibilityServiceRunning() || !isAccessibilityServiceEnabled(getApplicationContext(), MainService.class)) {
                Log.i(App.TAG, "[onResume] calling parseMessage(MSG_STOPPED)");
                myBroadcastReceiver.parseMessage(MSG_STOPPED);
            }
            else {
                Log.i(App.TAG, "[onResume] calling sendBroadcastMessage");
                mHandler.postDelayed(new Runnable() {
                    @Override
                    public void run() {
                        sendBroadcastMessage(MainActivity.MSG_GETSTARTSTATE);
                    }
                }, 800);
            }
        } else {
            Log.i(App.TAG, "[onResume] requestingAllPermissions is true");
        }
    }

    @Override
    protected void onRestart() {
        super.onRestart();
        //conditionallyShowDeleteAsset();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        handleIntent(intent);
    }

    void initDisableWidgets() {
        Log.i(App.TAG, "[initDisableWidgets] disabling");
        // set initial start button text, disable it, and set it to visible
        buttonStart.setText(stringStart);
        buttonStart.setEnabled(false);
        buttonStart.setVisibility(View.VISIBLE);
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
                        "Ali želite gumb Zaženi/Ustavi v oknu z obvestili?",
                        Snackbar.LENGTH_INDEFINITE);
                mySnackbar.setAction("Da", new View.OnClickListener() {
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
        if(intent == null || intent.getAction() == null || requestingAllPermissions)
            return;

        if("ACTION_SHOW_AND_START".equals(intent.getAction())) {
            Log.i(App.TAG, "[MainActivity:handleIntent] ACTION_SHOW_AND_START. Calling onStartButtonPressed");
            mHandler.postDelayed(new Runnable() {
                @Override
                public void run() {
                    onStartButtonPressed();
                }}, 500);
        } else {
            Log.i(App.TAG, "[MainActivity:handleIntent] End of handleIntent");
        }
    }

    @Override
    protected void onStart() {
        super.onStart();

        Log.i(App.TAG, "[onStart]");

        LocalBroadcastManager.getInstance(getApplicationContext()).registerReceiver(myBroadcastReceiver,
                new IntentFilter(MainActivity.BROADCAST_EVENT_NAME));

        initDisableWidgets();
    }

    @Override
    protected void onStop() {
        super.onStop();

        // We set requestingAllPermissions to false here for the following reasons:
        // 1) If it were true before, it means permission dialog such as "Allow mic recording?" was showing
        // and now the activity with that dialog is being closed, along with the dialog.
        // 2) This means that during next execution of code inside onResume we want the code there
        // to probe the service or directly receive a message inside broadcast receiver.
        // Such a message may be MSG_STOPPED, which in turn enables other views again, making sure
        // that user can continue interaction even after activity was closed/destroyed.

        Log.i(App.TAG, "[onStop] setting requestingAllPermissions = false");
        requestingAllPermissions = false;

        try {
        LocalBroadcastManager.getInstance(getApplicationContext()).unregisterReceiver(myBroadcastReceiver);
        } catch (IllegalArgumentException e) {
            Log.i(App.TAG, "[MainActivity] unregisterReceiver exception");
        }
    }

    void onStartButtonPressed() {
        if(!isAccessibilityServiceRunning() || !isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
            myBroadcastReceiver.parseMessage(MSG_CAN_INITSTART);
        else
            sendBroadcastMessage(MainActivity.MSG_CAN_INITSTART);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
    }

    /*public static boolean isAccessibilityServiceRunning() {
        return (MainService.serviceInstance != null);
    }*/

    /*
    // COMMENTED OUT -- DOESN'T WORK RELIABLY ON SOME DEVICES
    // based on source (renamed function): https://github.com/aosp-mirror/platform_frameworks_base/blob/main/core/java/com/android/internal/accessibility/util/AccessibilityUtils.java
    public static boolean isAccessibilityServiceRunning(Context context, Class<?> serviceClass) {
        ComponentName expectedComponent = new ComponentName(context, serviceClass);

        final AccessibilityManager am = (AccessibilityManager) context.getSystemService(
                Context.ACCESSIBILITY_SERVICE);
        final List<AccessibilityServiceInfo> enabledServices =
                am.getEnabledAccessibilityServiceList(AccessibilityServiceInfo.FEEDBACK_ALL_MASK);

        for (AccessibilityServiceInfo info : enabledServices) {
            ServiceInfo serviceInfo = info.getResolveInfo().serviceInfo;
            if (serviceInfo != null) {
                ComponentName activeComponent = new ComponentName(serviceInfo.packageName, serviceInfo.name);
                Log.i("UHO_Captions", "active component: " + activeComponent.toString() + "\nexpected component: " + expectedComponent.toString());
                if(activeComponent.equals(expectedComponent)) {
                    return true;
                }
            }
        }

        return false;
    }*/
    public static boolean isAccessibilityServiceRunning() {
        long heartbeat = App.heartbeat.get();
        boolean serviceRunningState = App.serviceRunning.get();

        long timeBetweenHeartbeat = System.currentTimeMillis() - heartbeat;

        boolean runningCondition1 = (timeBetweenHeartbeat < 3000);
        boolean runningCondition2 = (serviceRunningState == true);

        if(runningCondition1 && runningCondition2)
            return true;
        else
            return false;
    }


    void showEnableAccessibilityService() {
        if(isAccessibilityServiceRunning() && isAccessibilityServiceEnabled(getApplicationContext(), MainService.class)) {
            Log.i(App.TAG, "Accessibility service already enabled");
            helperOnRequestPermissionsResult(REQUEST_PERMISSION_ACCESSIBILITY);
            return;
        }
        // "running==true && enabled==false" will normally NOT occur because we set serviceInstance=null in MainService.java inside onUnbind and onDestroy
        // "running==false && enabled==true" MIGHT occur in some instances of app force stop -- in such a case it needs to be reenabled in accessibility settings
        String alertMessage;
        if(!isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
            alertMessage = "Aplikacijo UHO je za njeno delovanje treba omogočiti v nastavitvah za dostopnost:<br><br>1) Za prikaz podnapisov nad ostalimi okni<br>2) Za prikaz podnapisov aktivnega telefonskega pogovora z zajemanjem zvoka<br><b>Aplikacija NIKOLI ne shranjuje ali pošlija zvoka ali podnapisov preko interneta.</b><br><br>Pritisnite <b>Vredu</b>, da odprete nastavitve, najdete aplikacijo \"UHO podnapisi\" in jo omogočite."; // "Application UHO needs to be enabled in accessibility settings in order for it to work:<br><br>1) To draw captions over other windows<br>2) To display phone call captions by recording audio<br><b>App NEVER stores or sends audio or captions over internet.</b><br><br>Tap <b>Continue</b> to open settings, find app \"UHO Captions\" and turn it ON.";
        else    // this else case occurs when enabled==true and running==false
            alertMessage = "Aplikacije UHO zaradi napake sistema ne gre zagnati. V nastavitvah za dostopnost jo prosim ponovno izklopite in vklopite."; //"Application UHO has encountered an OS error. Please turn it OFF and back ON in accessibility settings.";

        Spanned spannedAlertMessage = Html.fromHtml(alertMessage, FROM_HTML_MODE_LEGACY);

        Log.i(App.TAG, "Accessibility service not enabled. Opening settings");
        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage(spannedAlertMessage);
        dlgAlert.setTitle("UHO - dovoljenje (dostopnost)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                startActivityForResult(new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS), REQUEST_PERMISSION_ACCESSIBILITY);
            }
        });
        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                onButtonStartEnable(true);
            }
        });
        dlgAlert.setOnCancelListener(new DialogInterface.OnCancelListener() {
            @Override
            public void onCancel(DialogInterface dialog) {
                onButtonStartEnable(true);
            }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    public void sendBroadcastMessage(int msg) {
        if(!isAccessibilityServiceRunning() || !isAccessibilityServiceEnabled(getApplicationContext(), MainService.class)) {
            Log.i(App.TAG, "[sendBroadcastMessage] accessibility service not enabled, returning");
            return;
        }

        //Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
        //serviceIntent.putExtra("msg", msg);
        //startForegroundService(serviceIntent);
        Intent intent = new Intent(MainService.BROADCAST_EVENT_NAME);
        intent.putExtra("msg", msg);
        //intent.setPackage(getPackageName());
        LocalBroadcastManager.getInstance(getApplicationContext()).sendBroadcast(intent);
        Log.i(App.TAG, "[sendBroadcastMessage] just called sendBroadcast");
    }

    public static class MyBroadcastReceiver extends BroadcastReceiver {
        WeakReference<MainActivity> mainActivityWeakReference;

        MyBroadcastReceiver(MainActivity mainActivity) {
            mainActivityWeakReference = new WeakReference<>(mainActivity);
        }

        @Override
        public void onReceive(Context context, Intent intent) {
            int msg = intent.getIntExtra("msg", -1);
            Log.i(App.TAG, "parsing msg");
            parseMessage(msg);
            Log.i(App.TAG, "parsed msg");
        }

        public void parseMessage(int msg) {
            MainActivity mainActivity = mainActivityWeakReference.get();
            if(mainActivity == null || mainActivity.isFinishing() || mainActivity.isDestroyed())
                return;
            
            switch(msg) {
                // additionally called upon MSG_GETSTARTSTATE
                case MSG_STARTED:
                    mainActivity.buttonStart.setText(mainActivity.stringStop);
                    mainActivity.buttonStart.setEnabled(true);
                    break;

                // triggered when it was started and then stopped
                case MSG_FINISHED:
                    Log.i(App.TAG, "MSG_FINISHED");
                    parseMessage(MSG_STOPPED);
                    mainActivity.conditionallyShowAppReviewDialog();
                    break;

                // triggered to signalize that it's not running
                // additionally called upon MSG_GETSTARTSTATE
                case MSG_STOPPED:
                    Log.i(App.TAG, "MSG_STOPPED");
                    mainActivity.buttonStart.setText(mainActivity.stringStart);
                    mainActivity.buttonStart.setEnabled(true);
                    break;

                case MSG_STARTERROR:
                    Log.i(App.TAG, "Inside broadcast onReceive, got MSG_STARTERROR");
                    Toast.makeText(mainActivity.getApplicationContext(), "Napaka pri zagonu.", Toast.LENGTH_LONG).show();
                    mainActivity.buttonStart.setText(mainActivity.stringStart);
                    mainActivity.buttonStart.setEnabled(true);
                    break;

                // additionally called upon MSG_GETSTARTSTATE
                case MSG_WAITSTART:
                    Toast.makeText(mainActivity.getApplicationContext(), "Podprogram se zaganja, prosim počakajte.", Toast.LENGTH_SHORT).show();
                    mainActivity.buttonStart.setText(mainActivity.stringStart);
                    mainActivity.buttonStart.setEnabled(false);
                    break;

                case MSG_CAN_INITSTART:
                    if(!mainActivity.requestingAllPermissions)
                        mainActivity.runSpeechRecognitionCheckPermissions();
                    break;

                case MSG_CAN_INITSTOP:
                    //Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
                    //serviceIntent.putExtra("msg", MSG_STARTSTOP);
                    //startForegroundService(serviceIntent);
                    mainActivity.sendBroadcastMessage(MSG_STARTSTOP);
                    break;

                /*case MSG_CAN_OPENSETTINGS:
                    Intent activityIntent = new Intent(MainActivity.this, SettingsActivity.class);
                    startActivity(activityIntent);
                    break;

                case MSG_CANT_OPENSETTINGS:
                    Toast.makeText(getApplicationContext(), "Za odpiranje nastavitev prvo ustavite izvajanje.", Toast.LENGTH_LONG).show();
                    break;
                 */
                default:
                    Log.i(App.TAG, "MyBroadcastReceiver got message value: " + msg);
            }
        }
    };

    void conditionallyShowAppReviewDialog() {
        int showFrequency = 5;

        SharedPreferences prefs;
        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);

        int runCount = prefs.getInt("runCount", 0);
        runCount++;

        SharedPreferences.Editor ed = prefs.edit();
        ed.putInt("runCount", runCount);
        ed.apply();

        if(runCount == 10) {
            AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(MainActivity.this);
            dlgAlert.setMessage(
                    HtmlCompat.fromHtml( //Html.fromHtml(
                            "Pozdravljeni! :) Izgleda, da ste aplikacijo UHO uporabljali že večkrat.<br>" +
                                    "V svojem razpoložljivem času razvijam aplikacije in naprave za osebe s posebnimi potrebami.<br>" +
                                    "Zelo bi mi pomagali, če bi lahko moje delo podprli z <b>donacijo</b>, prav vsak prispevek je dobrodošel!<br><br>" +
                                    "Hvala, da uporabljate aplikacijo!<br>" +
                                    "Blaž Kovačič, avtor aplikacije UHO",
                            HtmlCompat.FROM_HTML_MODE_COMPACT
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
            Log.i(App.TAG, "Launching review dialog");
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
                if(isAccessibilityServiceRunning() && isAccessibilityServiceEnabled(getApplicationContext(), MainService.class))
                    showEnableMicrophone();
                else {
                    Log.i(App.TAG, "Got REQUEST_PERMISSION_ACCESSIBILITY, but not enabled");
                    onButtonStartEnable(true);
                }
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
        // this gets called when returning from SettingsActivity (either by back button or "complete shutdown" button)
        // (note on order of execution: this gets called before onResume)

        Log.i(App.TAG, "onActivityResult: requestCode = " + requestCode + "; resultCode = " + resultCode);
        if(requestCode == REQUEST_CODE_SETTINGS && resultCode == RESULT_EXIT) {
            Log.i(App.TAG, "onActivityResult: finishing and removing task");
            shouldExitActivity = true;
            return;
        }

        // gets called after requesting accessibility service

        helperOnRequestPermissionsResult(requestCode);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions, @NonNull int[] grantResults) {
        // this callback gets called after requesting microphone permission
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        Log.i(App.TAG, String.format("Inside onRequestPermissionsResult with code %d", requestCode));

        if(grantResults[0] == PackageManager.PERMISSION_GRANTED)
            helperOnRequestPermissionsResult(requestCode);
        else {
            Log.i(App.TAG, "[onRequestPermissionsResult] mic permission not granted");
            onButtonStartEnable(true);
        }
    }

    public static boolean isHuaweiDevice() {    // (check by gpt)
        return Build.BRAND.equalsIgnoreCase("Huawei") ||
                Build.BRAND.equalsIgnoreCase("Honor"); // Honor is a Huawei sub-brand
    }

    boolean hasMicrophonePermission() {
        if(ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            Log.i(App.TAG, "Microphone permission already granted");
            return true;
        }

        return false;
    }

    void showEnableMicrophone() {
        if(hasMicrophonePermission()) {
            Log.i(App.TAG, "Already have microphone permission");
            helperOnRequestPermissionsResult(REQUEST_PERMISSION_MICROPHONE);
            return;
        }

        AlertDialog.Builder dlgAlert  = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO za zajem zvoka iz mikrofona potrebuje vaše dovoljenje.");
        dlgAlert.setTitle("UHO - dovoljenje (mikrofon)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                Log.i(App.TAG, "Requesting record audio permission");
                String[] permissions = {
                        Manifest.permission.RECORD_AUDIO
                };
                ActivityCompat.requestPermissions(MainActivity.this, permissions, REQUEST_PERMISSION_MICROPHONE);
            }
        });
        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                onButtonStartEnable(true);
            }
        });
        dlgAlert.setOnCancelListener(new DialogInterface.OnCancelListener() {
            @Override
            public void onCancel(DialogInterface dialog) {
                Log.i(App.TAG, "[showEnableMicrophone] dlgAlert onCancel");
                onButtonStartEnable(true);
            }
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
                            requestingAllPermissions = false;   // this enables "onResume()" code to update UI by communicating with service

                            //boolean appInForeground = App.isAppInForeground(); //getLifecycle().getCurrentState().isAtLeast(Lifecycle.State.RESUMED);
                            //if(!appInForeground) {
                            //    Log.i(App.TAG, "[mediaProjectionLauncher] Activity not in foreground");
                            //}

                            int resultCode = result.getResultCode();
                            if(resultCode != RESULT_OK) {
                                Log.i(App.TAG, "mediaProjectionLauncher: resultCode != RESULT_OK");
                                if(App.isAppInForeground())
                                    onButtonStartEnable(true);
                                return;
                            }

                            // run ASR using our media projection service
                            runSpeechRecognition(result);
                            //Intent resultIntent = result.getData();
                            //int resultCode = result.getResultCode();
                            //mediaProjection = mediaProjectionManager.getMediaProjection(resultCode, resultIntent);
                            //Log.i(App.TAG, "Got MediaProjection token. Running speech recognition.");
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
                mediaProjectionManager = getSystemService(MediaProjectionManager.class);
                Intent captureIntent = mediaProjectionManager.createScreenCaptureIntent();
                mediaProjectionLauncher.launch(captureIntent);
            }
        });

        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                onButtonStartEnable(true);
            }
        });

        dlgAlert.setOnCancelListener(new DialogInterface.OnCancelListener() {
            @Override
            public void onCancel(DialogInterface dialog) {
                onButtonStartEnable(true);
            }
        });

        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    /*void setMediaProjectionAndRunService() {
        Log.i(App.TAG, "Pridobivam mediaProjection");
        Intent resultIntent = mediaProjectionResult.getData();
        int resultCode = mediaProjectionResult.getResultCode();
        mediaProjection = mediaProjectionManager.getMediaProjection(resultCode, resultIntent);

        //Log.i(App.TAG, "Pridobil MediaProjection token. Nastavljam.");
        //MainService.serviceInstance.mediaProjection = mediaProjection;
        //MainService.serviceInstance.soundSource = SoundSource.startstream;

        Intent serviceIntent = new Intent(getApplicationContext(), MainService.class);
        serviceIntent.putExtra("code", resultCode);
        startForegroundService(serviceIntent);
        Log.i(App.TAG, "(Znova?) zagnal foreground service");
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
        LocalBroadcastManager.getInstance(getApplicationContext()).sendBroadcast(serviceIntent);
        //startForegroundService(serviceIntent);
        Log.i(App.TAG, "Started foreground service");
    }

    void onButtonStartEnable(boolean enable) {
        if(enable) {
            buttonStart.setEnabled(true);
            requestingAllPermissions = false;
        } else {
            // disable some widgets
            buttonStart.setEnabled(false);
            requestingAllPermissions = true;
        }
    }

    void showEnableAll() {
        //showEnableOverlay();
        onButtonStartEnable(false);
        showEnableAccessibilityService();
    }

    void runSpeechRecognitionCheckPermissions() {
        showEnableAll();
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
}
