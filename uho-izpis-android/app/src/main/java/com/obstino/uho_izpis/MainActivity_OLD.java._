// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

package com.obstino.uho_izpis;

import static android.text.Html.FROM_HTML_MODE_COMPACT;

import static java.lang.Math.ceil;

import androidx.activity.EdgeToEdge;
import androidx.activity.SystemBarStyle;
import androidx.activity.result.ActivityResult;
import androidx.activity.result.ActivityResultCallback;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.ActionBar;
import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.widget.Toolbar;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.lifecycle.LifecycleOwner;
import androidx.lifecycle.ViewModel;
import androidx.lifecycle.ViewModelProvider;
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
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioPlaybackCaptureConfiguration;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.provider.Settings;
import android.text.Html;
import android.text.TextUtils;
import android.text.method.LinkMovementMethod;
import android.util.Log;
import android.util.TypedValue;
import android.view.OrientationEventListener;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.webkit.WebView;
import android.widget.Button;

import android.media.projection.MediaProjectionManager;
import android.widget.TextView;
import android.widget.Toast;

import com.google.android.gms.tasks.OnCompleteListener;
import com.google.android.gms.tasks.Task;
import com.google.android.play.core.review.ReviewException;
import com.google.android.play.core.review.ReviewInfo;
import com.google.android.play.core.review.ReviewManager;
import com.google.android.play.core.review.ReviewManagerFactory;
import com.google.android.play.core.review.model.ReviewErrorCode;
import com.obstino.uho_izpis.databinding.ActivityMainBinding;

import java.util.Arrays;
import java.util.Objects;
import java.util.concurrent.CountDownLatch;

public class MainActivity extends AppCompatActivity {
    MainViewModel viewModel;

    WebView webview;
    Double fontSizeEm = 2.0;
    Integer numLinesBottomScroll = 3;   // when we're at most 3 lines before bottom of page, autoscroll down

    String backgroundColorLight = "#ffffff";
    String textColorErrorLight = "red";
    String textColorInitLight = "gray";
    String textColorSpeechLight = "black";

    String backgroundColorDark = "#121212";
    String textColorErrorDark = "red";
    String textColorInitDark = "lightgray";
    String textColorSpeechDark = "white";

    // Used to load the 'uho' library on application startup.
    static {
        System.loadLibrary("uho");
    }

    private ActivityMainBinding binding;
    final int REQUEST_PERMISSION_MICROPHONE = 100;

    static final int MSG_LOADING = 0;
    static final int MSG_STARTED = 1;
    static final int MSG_STARTERROR = 2;

    String MY_PREFS_NAME = "UhoSharedPreferences";

    String getInitColor() {
        return darkModeEnabled?textColorInitDark:textColorInitLight;
    }

    String getSpeechColor() {
        return darkModeEnabled?textColorSpeechDark:textColorSpeechLight;
    }

    String getErrorColor() {
        return darkModeEnabled?textColorErrorDark:textColorErrorLight;
    }

    String getBackgroundColor() {
        return darkModeEnabled?backgroundColorDark:backgroundColorLight;
    }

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

        binding = ActivityMainBinding.inflate(getLayoutInflater());
        setContentView(binding.getRoot());

        initialChangeDarkModeState();
        /*
        // Calculate ActionBar height
        TypedValue tv = new TypedValue();
        if (getTheme().resolveAttribute(android.R.attr.actionBarSize, tv, true))
        {
            int actionBarHeight = TypedValue.complexToDimensionPixelSize(tv.data,getResources().getDisplayMetrics());
            //Log.i("UHO1", String.format("actionBarHeight = %d", actionBarHeight));
            findViewById(R.id.textview_tmp).setPadding(0, actionBarHeight, 0, 0);
        }*/

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // Set donate button functionality
        findViewById(R.id.button_donate).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Uri uri = Uri.parse("https://www.obstino.org/uho_izpis/donate.php");
                Intent intent = new Intent(Intent.ACTION_VIEW, uri);
                startActivity(intent);
            }
        });

        // Set store rating functionality
        conditionallyShowAppReviewDialog();

        webview = findViewById(R.id.webview);
        //webview.setWebViewClient(new WebViewClient());
        //webview.setWebChromeClient(new WebChromeClient());
        webview.getSettings().setJavaScriptEnabled(true);
        webview.setVerticalScrollBarEnabled(true);

        ((TextView)findViewById(R.id.textview_privacy)).setMovementMethod(LinkMovementMethod.getInstance());

        parseNewText("Tukaj bo prikazano besedilo govora.", getInitColor());

        viewModel = new ViewModelProvider(this).get(MainViewModel.class);
        viewModel.setContext(getApplicationContext());
        viewModel.initLifecycle(getLifecycle());
        viewModel.setMainCallback(new MainViewModel.MainCallback() {
            @Override
            public void onReceiveMessage(int msg) {
                Log.i("UHO1", "Message: " + msg);
                switch (msg) {
                    case MSG_LOADING:
                        parseNewText("Nalaganje, prosim počakajte...", getInitColor());
                        break;

                    case MSG_STARTED:
                        parseNewText("Lahko pričnete z govorom.", getInitColor());
                        break;

                    case MSG_STARTERROR:
                        parseNewText("Napaka pri zagonu.", getErrorColor());
                        break;
                }
            }

            @Override
            public void onNewText(String text) {
                long systemTimeCurr = System.nanoTime();
                double elapsedSeconds = (double)(systemTimeCurr - systemTimePrev)/1.0e9;
                systemTimePrev = systemTimeCurr;

                onNewTextHandler(text, (float)elapsedSeconds);
                //incFullText = text;
                parseNewText(incFullText, getSpeechColor());
                Log.i("UHO1", "parseNewText");
            }
        });

        showEnableMicrophone(false);
    }

    int newLen = 0;
    int prevLen = 0;
    float prevLettersPerSec = 5.0f;
    float endIndex = 0.0f;
    long systemTimePrev = System.nanoTime();
    String incFullText;

    void onNewTextHandler(String fullText, float timeElapsedSeconds) {
        int minLettersPerSecond = 5;	// config
        int maxLettersPerSecond = 100;	// config
        float normalSecondsPerUpdate = viewModel.nativeGetTimeASR(); //0.6f;	// config
        float minSecondsPerLetter = 1.0f / (float)maxLettersPerSecond;
        float maxSecondsPerLetter = 1.0f / (float)minLettersPerSecond;

        //Log.i("UHO4", String.format("normalSecondsPerUpdate = %.3f\n", normalSecondsPerUpdate));
        //Log.i("UHO4", String.format("timeElapsedSeconds = %.4f\n", timeElapsedSeconds));

        newLen = fullText.length();
        if (newLen < prevLen) {
            prevLen = newLen;
            endIndex = Math.clamp(endIndex, 0.0f, (float)newLen);
        }

        float lettersPerSec;
        if (newLen == prevLen) {
            lettersPerSec = prevLettersPerSec; //maxLettersPerSecond;
        }
        else {
            float secondsPerLetter = normalSecondsPerUpdate / (float)(newLen - prevLen);
            //secondsPerLetter = Math.min(maxSecondsPerLetter, secondsPerLetter);	// in [sec]
            secondsPerLetter = Math.clamp(secondsPerLetter, minSecondsPerLetter, maxSecondsPerLetter);	// in [sec]
            lettersPerSec = 1.0f / secondsPerLetter;
            Log.i("UHO4", String.format("lettersPerSec = %.3f\n", lettersPerSec));
            prevLettersPerSec = lettersPerSec;
        }

        //int letterIncrement = (int)ceil(timeElapsedSeconds * lettersPerSec);
        float letterIncrement = timeElapsedSeconds * lettersPerSec;
        Log.i("UHO4", "letterIncrement = " + letterIncrement);

        endIndex += letterIncrement;

        if (endIndex >= (float)prevLen) {
            prevLen = newLen;
        }
        Log.i("UHO4", "endIndex = " + endIndex);
        Log.i("UHO4", "prevLen=" + prevLen + "  newLen=" + newLen);

        endIndex = Math.clamp(endIndex, 0.0f, (float)newLen);

        int tmp = (int)endIndex;
        incFullText = fullText.substring(0, tmp);
    }

    /*void onNewTextHandler(String fullText, float timeElapsedSeconds) {
        int minLettersPerSecond = 5;	// config
        int maxLettersPerSecond = 100;	// config
        float normalSecondsPerUpdate = viewModel.nativeGetTimeASR(); //0.6f;	// config
        float minSecondsPerLetter = 1.0f / (float)maxLettersPerSecond;
        float maxSecondsPerLetter = 1.0f / (float)minLettersPerSecond;

        Log.i("UHO1", String.format("normalSecondsPerUpdate = %.3f\n", normalSecondsPerUpdate));
        Log.i("UHO1", String.format("timeElapsedSeconds = %.4f\n", timeElapsedSeconds));

        newLen = fullText.length();
        if (newLen < prevLen) {
            prevLen = newLen;
            endIndex = (float)newLen;
        }

        float lettersPerSec;
        if (newLen == prevLen) {
            Log.i("UHO1", String.format("newLen = prevLen\n", timeElapsedSeconds));
            lettersPerSec = maxLettersPerSecond;
        }
        else {
            float secondsPerLetter = normalSecondsPerUpdate / (float)(newLen - prevLen);
            //secondsPerLetter = Math.min(maxSecondsPerLetter, secondsPerLetter);	// in [sec]
            secondsPerLetter = Math.clamp(secondsPerLetter, minSecondsPerLetter, maxSecondsPerLetter);	// in [sec]
            lettersPerSec = 1.0f / secondsPerLetter;
            Log.i("UHO1", String.format("lettersPerSec = %.3f\n", lettersPerSec));
        }

        //int letterIncrement = (int)ceil(timeElapsedSeconds * lettersPerSec);
        float letterIncrement = timeElapsedSeconds * lettersPerSec;
        //Log.i("UHO1", "letterIncrement = " + letterIncrement);

        endIndex += letterIncrement;
        if (endIndex >= (float)newLen) {
            endIndex = (float)newLen;
            prevLen = newLen;
        }

        int tmp = Math.clamp((int)endIndex, 0, (int)fullText.length());
        incFullText = fullText.substring(0, tmp);
    }*/

    boolean darkModeEnabled = false;

    void initialChangeDarkModeState() {
        changeDarkModeState(getResources().getConfiguration());
    }

    void changeDarkModeState(Configuration config) {
        int nightModeFlags = config.uiMode & Configuration.UI_MODE_NIGHT_MASK;
        if (nightModeFlags == Configuration.UI_MODE_NIGHT_YES) {
            darkModeEnabled = true;
        } else {
            darkModeEnabled = false;
        }
    }

    @Override
    public void onConfigurationChanged(@NonNull Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        changeDarkModeState(newConfig);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        viewModel.setMainCallback(null);
    }

    void conditionallyShowAppReviewDialog() {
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

    String prevText = "";
    void parseNewText(String newText, String fontColor) {
        if(newText == null || newText.isEmpty() || prevText.equals(newText))
            return;
        prevText = newText;

        newText = newText.replace("*", "</br></br>");

        String bodyStyle = "<body style='background-color:" + getBackgroundColor() + "'>";

        String htmlContent = "<html><head><meta charset='utf-8'/></head>" +
                bodyStyle +
                "<p id='content' style='font-size: " + fontSizeEm.toString() + "em; color: " + fontColor + "'>" + newText + "</p></body></html>";
        String js1 =
                "function emToPixelsQuick(emValue) {\n" +
                    "return emValue * parseFloat(getComputedStyle(document.body).fontSize);\n" +
                "}\n" +
                "\n" +
                "function updateGUI() {\n" +
                    "if(window.getSelection().toString().length === 0) {\n" +
                        "var pos = window.innerHeight + window.scrollY;\n" +
                        "var max = document.body.scrollHeight;\n" +
                        "document.open();\n" +
                        "document.write(\"" + htmlContent + "\");\n" +
                        "document.close();\n" +
                        "\n" +
                        "var lineHeight = 1.2 * emToPixelsQuick(" + fontSizeEm.toString() + ");\n" +
                        "if(pos >= (max - " + numLinesBottomScroll.toString() + "*lineHeight))\n" +
                            "window.scrollTo({ top: max, behavior: 'smooth' });\n" +
                    "}\n" +
                "}\n" +
                "if(window.getSelection().toString().length === 0) {\n" +
                    "updateGUI();\n" +
                "} else {\n" +
                    "document.addEventListener(\"selectionchange\", function myOnSel() { updateGUI(); document.removeEventListener(\"selectionchange\", myOnSel);\n });\n" +
                "}\n";
        webview.post(new Runnable() {
            @Override
            public void run() {
                webview.evaluateJavascript(js1, null);
            }
        });
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions, @NonNull int[] grantResults) {
        // this callback gets called after requesting microphone permission
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        Log.i("UHO1", String.format("Inside onRequestPermissionsResult with code %d", requestCode));

        if(grantResults[0] == PackageManager.PERMISSION_GRANTED)
            runSpeechRecognition();
        else {
            boolean shouldShow = ActivityCompat.shouldShowRequestPermissionRationale(MainActivity.this, Manifest.permission.RECORD_AUDIO);
            if(!shouldShow)
                showEnableMicrophone(true);
            else {
                showEnableMicrophone(false);
            }
        }
    }

    boolean hasMicrophonePermission() {
        if(ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            Log.i("UHO1", "Microphone permission already granted");
            return true;
        }

        return false;
    }

    ActivityResultLauncher<Intent> settingsLauncher = registerForActivityResult(
            new ActivityResultContracts.StartActivityForResult(),
            new ActivityResultCallback<ActivityResult>() {
                @Override
                public void onActivityResult(ActivityResult o) {
                    showEnableMicrophone(false);
                }
            }
    );

    void openSettings() {
        Intent intent = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS);
        Uri uri = Uri.fromParts("package", getPackageName(), null);
        intent.setData(uri);
        settingsLauncher.launch(intent);
    }

    void showEnableMicrophone(boolean showSettings) {
        if(hasMicrophonePermission()) {
            runSpeechRecognition();
            return;
        }

        String[] permissions = { Manifest.permission.RECORD_AUDIO };
        boolean shouldShow = ActivityCompat.shouldShowRequestPermissionRationale(MainActivity.this, Manifest.permission.RECORD_AUDIO);
        if(!shouldShow && !showSettings) {
            ActivityCompat.requestPermissions(MainActivity.this, permissions, REQUEST_PERMISSION_MICROPHONE);
            return;
        }

        AlertDialog.Builder dlgAlert = new AlertDialog.Builder(this);
        dlgAlert.setMessage("Aplikacija UHO za delovanje potrebuje dostop do mikrofona.");
        dlgAlert.setTitle("UHO - dovoljenje (mikrofon)");
        dlgAlert.setPositiveButton("Vredu", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                Log.i("UHO1", "Requesting record audio permission");
                if(showSettings)
                    openSettings();
                else
                    ActivityCompat.requestPermissions(MainActivity.this, permissions, REQUEST_PERMISSION_MICROPHONE);
            }
        });

        dlgAlert.setNegativeButton("Prekliči", new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                finish();
            }
        });
        dlgAlert.setCancelable(true);
        dlgAlert.create().show();
    }

    void runSpeechRecognition() {
        viewModel.start();
    }
}
