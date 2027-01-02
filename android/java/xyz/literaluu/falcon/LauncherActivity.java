package xyz.literaluu.falcon;

import android.Manifest;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ResultReceiver;
import android.provider.Settings;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.CookieManager;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

import org.json.JSONObject;

/** The launcher: its page in a web view, Microsoft's sign-in page in another, and the native side that does the work (native/launcher_jni.cpp). */
public final class LauncherActivity extends Activity {
    // Load onCreate rather than in a static initializer: GameActivity calls dataDirectory in its
    // own process and must not initialize the launcher's native library just to select folders.
    private native void nativeStart(byte[] home, byte[] roots);
    private native byte[] nativeMessage(byte[] message);
    private native void nativeSignInDone(byte[] url, byte[] error);

    private static final String DOWNLOAD_CHANNEL = "falcon_downloads";
    private static final int DOWNLOAD_NOTIFICATION = 41;
    private static final int NOTIFICATION_PERMISSION_REQUEST = 42;
    private static final int FOLDER_SELECTION_REQUEST = 43;
    private static final int WRITE_PERMISSION_REQUEST = 44;
    static final int GAME_RUNNING = 1;
    static final int GAME_STOPPED = 2;
    static final String EXTRA_GAME_STATE_RECEIVER = "gameStateReceiver";
    private static final String DATA_DIR_ENV = "FALCON_DATA_DIR";
    private static final String GAME_DIR_ENV = "FALCON_GAME_DIR";
    private static final String LEGACY_DATA_DIR = ".local/share/Falcon";
    private static final String LEGACY_GAME_DIR = ".minecraft";

    private FrameLayout root;
    private WebView page;
    private WebView signIn;
    private boolean darkTheme;
    private boolean downloadActive;
    private String downloadLabel = "";
    private long downloadDone;
    private long downloadTotal;
    private boolean notificationPermissionRequested;

    // GameActivity runs in another process. ResultReceiver keeps the callback in this process and
    // delivers it on the main thread, where the native launcher bridge is safe to call.
    private final ResultReceiver gameStateReceiver = new ResultReceiver(new Handler(Looper.getMainLooper())) {
        @Override
        protected void onReceiveResult(int resultCode, Bundle resultData) {
            if (resultCode != GAME_RUNNING && resultCode != GAME_STOPPED) return;
            boolean running = resultCode == GAME_RUNNING;
            nativeMessage(utf8("{\"id\":0,\"method\":\"setGameRunning\",\"params\":{\"running\":" + running + "}}"));
        }
    };

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        System.loadLibrary("falcon_launcher");
        darkTheme = getPreferences(MODE_PRIVATE).getBoolean("darkTheme", false);
        applyTheme(darkTheme);
        root = new FrameLayout(this);
        root.setBackgroundColor(themeBackground());
        setContentView(root);
        hideSystemUi();
        try {
            dataDirectory(this);
            nativeStart(utf8(getFilesDir().getAbsolutePath()), utf8(roots(this).getAbsolutePath()));
            if (getIntent().getBooleanExtra("cancelLaunch", false)) cancelLaunch();
            page = new WebView(this);
            page.setBackgroundColor(themeBackground());
            WebSettings settings = page.getSettings();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) settings.setForceDark(WebSettings.FORCE_DARK_OFF);
            settings.setJavaScriptEnabled(true);
            settings.setDomStorageEnabled(true);
            // The bundled page is responsive. Use its device-width viewport instead of scaling a
            // fixed-size desktop layout down to the phone screen.
            settings.setUseWideViewPort(false);
            settings.setLoadWithOverviewMode(false);
            page.setWebViewClient(new WebViewClient() {
                @Override
                public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                    return true;  // the page never leaves itself
                }
            });
            page.addJavascriptInterface(new Object() {
                @JavascriptInterface
                public void post(String message) {
                    runOnUiThread(() -> answer(new String(nativeMessage(utf8(message)), StandardCharsets.UTF_8)));
                }
            }, "FalconHost");
            root.addView(page);
            page.loadDataWithBaseURL("https://falcon.invalid/", launcherPage(), "text/html", "utf-8", null);
            maybeAskForFilesAccess();
        } catch (IOException e) {
            throw new IllegalStateException("the app's own files are missing", e);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) hideSystemUi();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        // Keep the system navigation buttons out of the launcher's WebView. Sticky immersion lets
        // a swipe reveal them temporarily without leaving immersive mode after the first swipe.
        int systemUi = getWindow().getDecorView().getSystemUiVisibility();
        systemUi |= View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
        getWindow().getDecorView().setSystemUiVisibility(systemUi);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        if (intent.getBooleanExtra("cancelLaunch", false)) cancelLaunch();
    }

    // Keep the page's responsive viewport. The host bridge uses the WebView2-compatible names below.
    private String launcherPage() throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (InputStream in = getAssets().open("launcher.html")) {
            copy(in, bytes);
        }
        String html = bytes.toString("UTF-8");
        String bridge = "<script>(function(){var l=[];window.chrome=window.chrome||{};window.chrome.webview={postMessage:function(m){FalconHost.post(m)},"
                + "addEventListener:function(t,f){l.push(f)}};window.falconReceive=function(m){l.forEach(function(f){f({data:m})})}})();</script>";
        int head = html.indexOf("<head>");
        return head < 0 ? bridge + html : html.substring(0, head + 6) + bridge + html.substring(head + 6);
    }

    private void answer(String json) {
        if (page != null && !json.isEmpty()) {
            page.evaluateJavascript("window.falconReceive && window.falconReceive(" + org.json.JSONObject.quote(json) + ")", null);
        }
    }

    private int themeBackground() {
        return darkTheme ? 0xff121014 : 0xfff7f4f5;
    }

    private void applyTheme(boolean dark) {
        if (darkTheme != dark) {
            darkTheme = dark;
            getPreferences(MODE_PRIVATE).edit().putBoolean("darkTheme", dark).apply();
        }
        final int background = themeBackground();
        getWindow().setStatusBarColor(background);
        getWindow().setNavigationBarColor(background);
        int systemUi = getWindow().getDecorView().getSystemUiVisibility();
        if (dark) {
            systemUi &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            systemUi &= ~View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
        } else {
            systemUi |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O_MR1) systemUi |= View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
        }
        getWindow().getDecorView().setSystemUiVisibility(systemUi);
        if (root != null) root.setBackgroundColor(background);
        if (page != null) page.setBackgroundColor(background);
        if (signIn != null) signIn.setBackgroundColor(background);
    }

    private void updateFromMessage(String text) {
        try {
            JSONObject message = new JSONObject(text);
            if (!"state".equals(message.optString("event"))) return;
            JSONObject state = message.optJSONObject("state");
            if (state == null) return;
            JSONObject settings = state.optJSONObject("settings");
            if (settings != null && settings.has("darkTheme")) applyTheme(settings.optBoolean("darkTheme", darkTheme));
            updateDownloadNotification(state.optJSONObject("game"));
        } catch (Exception ignored) {
            // A malformed bridge message must not interrupt the launcher or its downloads.
        }
    }

    private static boolean isDownloadPhase(String phase) {
        return "version".equals(phase) || "client".equals(phase) || "extract".equals(phase)
                || "assets".equals(phase) || "tables".equals(phase);
    }

    private void updateDownloadNotification(JSONObject game) {
        if (game == null) return;
        String phase = game.optString("phase", "");
        downloadActive = "working".equals(game.optString("status", "")) && isDownloadPhase(phase);
        if (!downloadActive) {
            dismissDownloadNotification();
            return;
        }
        downloadLabel = game.optString("label", "Downloading game files");
        downloadDone = game.optLong("done", 0);
        downloadTotal = game.optLong("total", 0);
        showDownloadNotification();
    }

    private void showDownloadNotification() {
        if (!downloadActive) return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            if (!notificationPermissionRequested) {
                notificationPermissionRequested = true;
                requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, NOTIFICATION_PERMISSION_REQUEST);
            }
            return;
        }
        NotificationManager manager = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        if (manager == null) return;
        manager.createNotificationChannel(new NotificationChannel(DOWNLOAD_CHANNEL, "Btelcon New downloads", NotificationManager.IMPORTANCE_LOW));
        Intent open = new Intent(this, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        PendingIntent openIntent = PendingIntent.getActivity(this, 1, open,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        Intent cancel = new Intent(this, LauncherActivity.class).putExtra("cancelLaunch", true)
                .addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        PendingIntent cancelIntent = PendingIntent.getActivity(this, 2, cancel,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        boolean indeterminate = downloadTotal <= 0;
        int progress = indeterminate ? 0 : (int) Math.min(100, downloadDone * 100.0 / downloadTotal);
        Notification notification = new Notification.Builder(this, DOWNLOAD_CHANNEL)
                .setSmallIcon(android.R.drawable.stat_sys_download)
                .setContentTitle("Btelcon New download")
                .setContentText(downloadLabel)
                .setStyle(new Notification.BigTextStyle().bigText(downloadLabel))
                .setProgress(100, progress, indeterminate)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setContentIntent(openIntent)
                .addAction(android.R.drawable.ic_menu_close_clear_cancel, "Cancel", cancelIntent)
                .build();
        manager.notify(DOWNLOAD_NOTIFICATION, notification);
    }

    private void dismissDownloadNotification() {
        NotificationManager manager = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        if (manager != null) manager.cancel(DOWNLOAD_NOTIFICATION);
    }

    private void cancelLaunch() {
        downloadActive = false;
        dismissDownloadNotification();
        nativeMessage(utf8("{\"id\":0,\"method\":\"cancelLaunch\"}"));
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == NOTIFICATION_PERMISSION_REQUEST && grantResults.length > 0
                && grantResults[0] == PackageManager.PERMISSION_GRANTED) showDownloadNotification();
    }

    // ---- called by the native side, from any thread ----

    void emit(byte[] json) {
        String text = new String(json, StandardCharsets.UTF_8);
        runOnUiThread(() -> {
            updateFromMessage(text);
            answer(text);
        });
    }

    void quit(byte[] unused) {
        runOnUiThread(() -> {
            downloadActive = false;
            dismissDownloadNotification();
            finish();
        });
    }

    void minimize(byte[] unused) {
        runOnUiThread(() -> moveTaskToBack(true));
    }

    void openFolder(byte[] data) {
        try {
            JSONObject request = new JSONObject(new String(data, StandardCharsets.UTF_8));
            String folder = request.getString("path");
            String which = request.getString("which");
            runOnUiThread(() -> {
                Intent intent = new Intent(this, FolderActivity.class)
                        .putExtra(FolderActivity.EXTRA_PATH, folder)
                        .putExtra(FolderActivity.EXTRA_WHICH, which);
                startActivityForResult(intent, FOLDER_SELECTION_REQUEST);
            });
        } catch (org.json.JSONException e) {
            Log.w("Falcon", "Invalid folder request", e);
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != FOLDER_SELECTION_REQUEST || resultCode != RESULT_OK || data == null) return;
        String path = data.getStringExtra(FolderActivity.EXTRA_PATH);
        String which = data.getStringExtra(FolderActivity.EXTRA_WHICH);
        if (path == null || which == null) return;
        try {
            JSONObject params = new JSONObject();
            params.put("path", path);
            params.put("which", which);
            JSONObject message = new JSONObject();
            message.put("id", 0);
            message.put("method", "selectFolder");
            message.put("params", params);
            String response = new String(nativeMessage(utf8(message.toString())), StandardCharsets.UTF_8);
            answer(response);
        } catch (org.json.JSONException e) {
            Log.w("Falcon", "Could not return the selected folder", e);
        }
    }

    void openUrl(byte[] url) {
        String address = new String(url, StandardCharsets.UTF_8);
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(address)));
            } catch (ActivityNotFoundException e) {
                // no browser: nothing to open it in
            }
        });
    }

    void beginSignIn(byte[] data) {
        String[] parts = new String(data, StandardCharsets.UTF_8).split("\n", 2);
        runOnUiThread(() -> {
            closeSignIn();
            signIn = new WebView(this);
            signIn.setBackgroundColor(themeBackground());
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) signIn.getSettings().setForceDark(WebSettings.FORCE_DARK_OFF);
            signIn.getSettings().setJavaScriptEnabled(true);
            signIn.getSettings().setDomStorageEnabled(true);
            signIn.setWebViewClient(new WebViewClient() {
                private boolean finished(String url) {
                    if (!url.startsWith(parts[1])) return false;
                    closeSignIn();
                    nativeSignInDone(utf8(url), utf8(""));
                    return true;
                }

                @Override
                public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                    return finished(request.getUrl().toString());
                }

                @Override
                public void onPageStarted(WebView view, String url, android.graphics.Bitmap icon) {
                    if (finished(url)) view.stopLoading();
                }
            });
            root.addView(signIn, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            signIn.requestFocus(View.FOCUS_DOWN);
            signIn.loadUrl(parts[0]);
        });
    }

    void endSignIn(byte[] unused) {
        runOnUiThread(this::closeSignIn);
    }

    void startGame(byte[] data) {
        String[] lines = new String(data, StandardCharsets.UTF_8).split("\n", -1);
        String[] arguments = new String[lines.length - 1];
        System.arraycopy(lines, 1, arguments, 0, arguments.length);
        CookieManager.getInstance().flush();
        runOnUiThread(() -> {
            Intent intent = new Intent(this, GameActivity.class)
                    .putExtra("token", lines[0])
                    .putExtra("arguments", arguments)
                    .putExtra(EXTRA_GAME_STATE_RECEIVER, gameStateReceiver);
            try {
                startActivity(intent);
            } catch (ActivityNotFoundException e) {
                Log.w("Falcon", "Could not start GameActivity", e);
                gameStateReceiver.send(GAME_STOPPED, Bundle.EMPTY);
            }
        });
    }

    private void closeSignIn() {
        if (signIn == null) return;
        root.removeView(signIn);
        signIn.destroy();
        signIn = null;
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (signIn != null && signIn.canGoBack()) {
            signIn.goBack();
        } else if (signIn != null) {
            closeSignIn();
            nativeSignInDone(utf8(""), utf8("cancelled"));
        } else {
            cancelLaunch();
            super.onBackPressed();
        }
    }

    @Override
    protected void onDestroy() {
        if (isFinishing()) dismissDownloadNotification();
        super.onDestroy();
    }

    /**
     * Select the app-private launcher data and client game folders before either native process starts.
     * Older builds kept launcher data in files/.local/share/Falcon and the client in files/.minecraft.
     * Move each tree to its new place without overwriting a conflicting destination. A failed merge
     * leaves the old tree in place and selects it explicitly, rather than silently stranding its data.
     */
    static File dataDirectory(Activity activity) {
        File files = activity.getFilesDir();
        File target = new File(files, "Falcon");
        File legacy = new File(files, LEGACY_DATA_DIR);
        File selected = target;
        if (legacy.exists() && !legacy.isDirectory()) {
            Log.w("Falcon", "The legacy data path is not a folder; it was left untouched");
        } else if (legacy.exists() && !legacy.getAbsoluteFile().equals(target.getAbsoluteFile()) && !migrateFolder(legacy, target, files)) {
            // A destination can exist after a failed merge. Use the complete legacy folder, not that
            // partial destination, whenever the old data is still available.
            Log.w("Falcon", "The data folder could not be migrated completely; legacy data was kept");
            if (legacy.isDirectory()) selected = legacy;
        }
        if (!selected.isDirectory() && !selected.mkdirs() && !selected.isDirectory()) {
            if (legacy.isDirectory()) selected = legacy;
            else Log.w("Falcon", "The app-private data folder could not be created");
        }
        try {
            Os.setenv(DATA_DIR_ENV, selected.getAbsolutePath(), true);
        } catch (ErrnoException e) {
            // dirs.cpp also has the files/Falcon fallback when HOME is supplied by the JNI entry point.
            Log.w("Falcon", "Could not set the native data directory", e);
        }
        gameDirectory(activity, selected);
        return selected;
    }

    /**
     * Once, ask for the access the visible game home needs (all-files access on Android 11+, the
     * storage permission before). Denying or skipping keeps the app-private game folder; the shared
     * one is picked up from the next launch, which is when dataDirectory reads it again.
     */
    private void maybeAskForFilesAccess() {
        if (getPreferences(MODE_PRIVATE).getBoolean("askedAllFiles", false)) return;
        if (Build.VERSION.SDK_INT >= 30) {
            if (Environment.isExternalStorageManager()) return;
            getPreferences(MODE_PRIVATE).edit().putBoolean("askedAllFiles", true).apply();
            try {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName()));
                startActivity(intent);
            } catch (ActivityNotFoundException e) {
                Log.w("Falcon", "The all-files-access settings screen could not be opened", e);
            }
        } else if (checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) != PackageManager.PERMISSION_GRANTED) {
            getPreferences(MODE_PRIVATE).edit().putBoolean("askedAllFiles", true).apply();
            requestPermissions(new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE}, WRITE_PERMISSION_REQUEST);
        }
    }

    /**
     * The game's visible home on internal storage: the folder "btelcon/games" at the root of shared
     * storage, where saves, options and packs can be browsed and managed like any other files. Null
     * when the app may not write there (no all-files access), in which case the app-private folder
     * selected before is kept.
     */
    private static File sharedGamesDirectory(Activity activity) {
        boolean allowed;
        if (Build.VERSION.SDK_INT >= 30) {
            allowed = Environment.isExternalStorageManager();
        } else {
            allowed = activity.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
        }
        if (!allowed) return null;
        File home = new File(Environment.getExternalStorageDirectory(), "btelcon/games");
        if (!home.isDirectory() && !home.mkdirs() && !home.isDirectory()) return null;
        return home.canWrite() ? home : null;
    }

    private static boolean isFreshFolder(File folder) {
        if (!folder.exists()) return true;
        String[] children = folder.list();
        return children == null || children.length == 0;
    }

    /** Select the client's options/saves folder. This is separate from the versioned download folder. */
    private static void gameDirectory(Activity activity, File data) {
        File files = activity.getFilesDir();
        File appPrivate = new File(data, "game");
        File legacy = new File(files, LEGACY_GAME_DIR);
        File shared = sharedGamesDirectory(activity);
        File target = shared != null ? shared : appPrivate;
        File selected = target;
        // The first time the visible shared home is offered, move the app-private game folder into
        // it (worlds, options and packs follow; migrateFolder keeps the old folder aside as a
        // backup). A shared folder that already has content is left exactly as it is.
        if (shared != null && !shared.getAbsoluteFile().equals(appPrivate.getAbsoluteFile())
                && isFreshFolder(shared) && appPrivate.isDirectory() && !migrateFolder(appPrivate, shared, files)) {
            Log.w("Falcon", "The game folder could not be moved to the shared folder; the app-private one was kept");
            selected = appPrivate;
        }
        if (legacy.exists() && !legacy.isDirectory()) {
            Log.w("Falcon", "The legacy game path is not a folder; it was left untouched");
        } else if (legacy.exists() && !legacy.getAbsoluteFile().equals(target.getAbsoluteFile()) && !migrateFolder(legacy, target, files)) {
            Log.w("Falcon", "The game folder could not be migrated completely; legacy game data was kept");
            if (legacy.isDirectory()) selected = legacy;
        }
        if (!selected.isDirectory() && !selected.mkdirs() && !selected.isDirectory()) {
            if (legacy.isDirectory()) selected = legacy;
            else Log.w("Falcon", "The game folder could not be created");
        }
        try {
            Os.setenv(GAME_DIR_ENV, selected.getAbsolutePath(), true);
        } catch (ErrnoException e) {
            Log.w("Falcon", "Could not set the native game directory", e);
        }
    }

    private static boolean migrateFolder(File source, File target, File files) {
        if (!source.exists() || source.getAbsoluteFile().equals(target.getAbsoluteFile())) return true;
        if (!source.isDirectory()) return false;
        if (!target.exists() && source.renameTo(target)) return true;
        if (!target.isDirectory() && !target.mkdirs() && !target.isDirectory()) return false;
        // Do not delete the source unless every entry is present or a destination conflict was
        // found. Once the merge is complete, rename the old folder aside as a backup. Recursive
        // deletion could leave a partially deleted legacy folder if one file could not be removed.
        if (!mergeData(source, target)) return false;
        return preserveMigratedLegacy(files, source);
    }

    private static boolean preserveMigratedLegacy(File files, File legacy) {
        String name = legacy.getName().isEmpty() ? "Falcon" : legacy.getName();
        File backup = new File(files, name + ".migrated-backup");
        for (int suffix = 1; backup.exists(); ++suffix) {
            backup = new File(files, name + ".migrated-backup-" + suffix);
        }
        // A rename within the app-private files directory is atomic on the filesystems Android uses.
        // If it fails, the legacy folder remains in place and the caller selects it.
        return legacy.renameTo(backup);
    }

    private static boolean mergeData(File source, File destination) {
        File[] children = source.listFiles();
        if (children == null) return false;
        boolean complete = true;
        for (File child : children) {
            File out = new File(destination, child.getName());
            if (child.isDirectory()) {
                if (out.exists() && !out.isDirectory()) {
                    complete = false;
                    continue;
                }
                if (!out.isDirectory() && !out.mkdirs() && !out.isDirectory()) {
                    complete = false;
                    continue;
                }
                if (!mergeData(child, out)) complete = false;
            } else if (child.isFile()) {
                if (out.exists()) {
                    if (!out.isFile() || !sameContent(child, out)) complete = false;
                } else if (!copyFile(child, out)) {
                    complete = false;
                }
            }
        }
        return complete;
    }

    private static boolean copyFile(File source, File destination) {
        File parent = destination.getParentFile();
        if (parent == null) return false;
        File temporary;
        try {
            temporary = File.createTempFile("falcon-migration-", ".tmp", parent);
        } catch (IOException e) {
            return false;
        }
        boolean copied = false;
        try (FileInputStream in = new FileInputStream(source); FileOutputStream out = new FileOutputStream(temporary)) {
            copy(in, out);
            copied = true;
        } catch (IOException e) {
            copied = false;
        }
        if (copied && temporary.renameTo(destination)) {
            destination.setLastModified(source.lastModified());
            return true;
        }
        temporary.delete();
        return false;
    }

    private static boolean sameContent(File first, File second) {
        if (first.length() != second.length()) return false;
        try (FileInputStream a = new FileInputStream(first); FileInputStream b = new FileInputStream(second)) {
            byte[] left = new byte[65536], right = new byte[65536];
            for (;;) {
                int an = a.read(left), bn = b.read(right);
                if (an != bn) return false;
                if (an < 0) return true;
                for (int i = 0; i < an; ++i) if (left[i] != right[i]) return false;
            }
        } catch (IOException e) {
            return false;
        }
    }

    static byte[] utf8(String text) {
        return text.getBytes(StandardCharsets.UTF_8);
    }

    /** The certificates the native side checks servers against, put where it can read them as a file. */
    static File roots(Activity activity) throws IOException {
        File file = new File(activity.getFilesDir(), "cacert.pem");
        try (InputStream in = activity.getAssets().open("cacert.pem"); OutputStream out = new FileOutputStream(file)) {
            copy(in, out);
        }
        return file;
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        for (int n = in.read(buffer); n > 0; n = in.read(buffer)) out.write(buffer, 0, n);
    }
}
