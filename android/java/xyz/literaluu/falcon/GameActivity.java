package xyz.literaluu.falcon;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ResultReceiver;
import android.system.ErrnoException;
import android.system.Os;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;

/** The game: a surface for it to draw on, the fingers and keys handed to it, and the thread it runs on (native/game_jni.cpp). It has a process of its own. */
public final class GameActivity extends Activity implements SurfaceHolder.Callback {
    static {
        System.loadLibrary("falcon_game");
    }

    private native int nativeRun(byte[] home, byte[] roots, byte[][] arguments, byte[] token);
    private native void nativeSurface(android.view.Surface surface);
    private native void nativeTouch(int phase, int finger, float x, float y);
    private native void nativeKey(int key, int action, int mods);
    private native void nativeChar(int codePoint);
    private native void nativeClose();

    private static final int LINES = 540;  // the picture is drawn this many pixels high at most and scaled up: a phone's GPU is far from a desktop's

    private Screen screen;
    private Thread game;
    private float scale = 1.0f;
    private volatile String error;
    private ResultReceiver gameStateReceiver;
    private boolean gameRunningReported;
    private boolean gameStoppedReported;

    // An IME can send a printable key through sendKeyEvent and then commit the same text. Keep the
    // key's character until this callback finishes; commitText cancels that pending delivery.
    private final Handler inputHandler = new Handler(Looper.getMainLooper());
    private final ArrayDeque<Integer> pendingImeChars = new ArrayDeque<>();
    private boolean imeFlushScheduled;
    private final Runnable flushImeChars = () -> {
        imeFlushScheduled = false;
        while (!pendingImeChars.isEmpty()) nativeChar(pendingImeChars.removeFirst());
    };

    /** The surface, which is also what the on-screen keyboard types into. */
    private final class Screen extends SurfaceView {
        Screen(Context context) {
            super(context);
            setFocusable(true);
            setFocusableInTouchMode(true);
        }

        @Override
        public boolean onCheckIsTextEditor() {
            return true;
        }

        @Override
        public InputConnection onCreateInputConnection(EditorInfo info) {
            // (a "visible password" field: the keyboard sends each letter as it is typed, with no guessing at words)
            info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
            info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_ACTION_SEND;
            return new BaseInputConnection(this, false) {
                @Override
                public boolean commitText(CharSequence text, int position) {
                    GameActivity.this.commitImeText(text);
                    return true;
                }

                @Override
                public boolean sendKeyEvent(KeyEvent event) {
                    GameActivity.this.dispatchImeKey(event);
                    return true;
                }

                @Override
                public boolean setComposingText(CharSequence text, int position) {
                    return true;
                }

                @Override
                public boolean deleteSurroundingText(int before, int after) {
                    for (int i = 0; i < before; ++i) tap(259);  // Backspace
                    return true;
                }

                @Override
                public boolean performEditorAction(int action) {
                    tap(257);  // Enter
                    return true;
                }
            };
        }
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        gameStateReceiver = (ResultReceiver) getIntent().getParcelableExtra(LauncherActivity.EXTRA_GAME_STATE_RECEIVER);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        screen = new Screen(this);
        screen.getHolder().addCallback(this);
        screen.addOnLayoutChangeListener((view, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom) -> {
            int width = right - left;
            int height = bottom - top;
            if (width <= 0 || height <= 0) return;
            scale = Math.min(1.0f, LINES / (float) height);
            screen.getHolder().setFixedSize(Math.round(width * scale), Math.round(height * scale));
        });
        setContentView(screen);
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    private void reportRunning() {
        if (gameRunningReported || gameStoppedReported) return;
        gameRunningReported = true;
        if (gameStateReceiver != null) gameStateReceiver.send(LauncherActivity.GAME_RUNNING, Bundle.EMPTY);
    }

    private void reportStopped() {
        if (gameStoppedReported) return;
        gameStoppedReported = true;
        if (gameStateReceiver != null) gameStateReceiver.send(LauncherActivity.GAME_STOPPED, Bundle.EMPTY);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        nativeSurface(holder.getSurface());
        if (game != null) return;
        String token = getIntent().getStringExtra("token");
        String[] words = getIntent().getStringArrayExtra("arguments");
        if (token == null || words == null) {
            reportStopped();  // started by anything but the launcher
            finish();
            return;
        }
        // The game has its own Android process; select and migrate the same app-private folders here too.
        LauncherActivity.dataDirectory(this);
        words = withBenchmark(words);
        byte[][] arguments = new byte[words.length][];
        for (int i = 0; i < words.length; ++i) arguments[i] = LauncherActivity.utf8(words[i]);
        final byte[] home = LauncherActivity.utf8(getFilesDir().getAbsolutePath());
        final byte[] roots;
        try {
            roots = LauncherActivity.utf8(LauncherActivity.roots(this).getAbsolutePath());
        } catch (IOException e) {
            reportStopped();
            finish();
            return;
        }
        game = new Thread(null, () -> {
            nativeRun(home, roots, arguments, LauncherActivity.utf8(token));
            runOnUiThread(this::ended);
        }, "game", 16 * 1024 * 1024);  // (world generation recurses far deeper than a thread's usual megabyte)
        game.start();
        reportRunning();
    }

    /**
     * An automated benchmark (tools/android_bench.ps1): a line "seconds speed world" left in the app's external files by adb makes the next
     * game fly that long through that world, print its frame times to logcat and close, without saving anything. Used once.
     */
    private String[] withBenchmark(String[] words) {
        File dir = getExternalFilesDir(null);
        File file = dir == null ? null : new File(dir, "bench.txt");
        if (file == null || !file.isFile()) return words;
        try (BufferedReader in = new BufferedReader(new FileReader(file))) {
            String[] line = in.readLine().trim().split(" ", 3);
            double seconds = Double.parseDouble(line[0]), speed = Double.parseDouble(line[1]);
            Os.setenv("FALCON_BENCH_SPEED", Double.toString(speed), true);
            if (speed == 0) Os.setenv("FALCON_BENCH_STILL", "1", true);
            for (String more = in.readLine(); more != null; more = in.readLine()) {  // FALCON_NAME=value switches to compare
                String[] pair = more.trim().split("=", 2);
                if (pair.length == 2 && pair[0].startsWith("FALCON_")) Os.setenv(pair[0], pair[1], true);
            }
            ArrayList<String> all = new ArrayList<>(Arrays.asList(words));
            Collections.addAll(all, "--bench", Double.toString(seconds), "--play", line[2]);
            return all.toArray(new String[0]);
        } catch (IOException | ErrnoException | RuntimeException e) {
            return words;
        } finally {
            file.delete();
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        nativeSurface(null);
    }

    private void ended() {
        reportStopped();
        if (error == null) {
            quit();
            return;
        }
        new AlertDialog.Builder(this).setTitle("Btelcon New").setMessage(error).setCancelable(false).setPositiveButton("OK", (dialog, which) -> quit()).show();
    }

    // The native side keeps state for the life of a process: the next game gets a new one.
    private void quit() {
        reportStopped();
        finish();
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override
    protected void onDestroy() {
        if (isFinishing()) reportStopped();
        if (game != null && isFinishing()) nativeClose();
        super.onDestroy();
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < event.getPointerCount(); ++i) {
                nativeTouch(3, event.getPointerId(i), event.getX(i) * scale, event.getY(i) * scale);  // cancelled, not a click
            }
            return true;
        }
        if (action == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < event.getPointerCount(); ++i) {
                nativeTouch(1, event.getPointerId(i), event.getX(i) * scale, event.getY(i) * scale);
            }
            return true;
        }
        int i = event.getActionIndex();
        boolean down = action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN;
        boolean up = action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP;
        if (down || up) nativeTouch(down ? 0 : 2, event.getPointerId(i), event.getX(i) * scale, event.getY(i) * scale);
        return true;
    }

    private void tap(int key) {
        nativeKey(key, 1, 0);  // GLFW press
        nativeKey(key, 0, 0);  // GLFW release
    }

    private void commitImeText(CharSequence text) {
        inputHandler.removeCallbacks(flushImeChars);
        imeFlushScheduled = false;
        pendingImeChars.clear();  // committed text supersedes any printable key events from the same IME callback
        for (int offset = 0; offset < text.length();) {
            int codePoint = Character.codePointAt(text, offset);
            nativeChar(codePoint);
            offset += Character.charCount(codePoint);
        }
    }

    private void dispatchImeKey(KeyEvent event) {
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        int key = glfwKey(event.getKeyCode());
        int mods = (event.isShiftPressed() ? 1 : 0) | (event.isCtrlPressed() ? 2 : 0) | (event.isAltPressed() ? 4 : 0);
        int action = !down ? 0 : event.getRepeatCount() > 0 ? 2 : 1;  // GLFW release / press / repeat
        if (key != 0) nativeKey(key, action, mods);
        if (down && !event.isCtrlPressed()) {
            int typed = event.getUnicodeChar();
            if (typed >= 32) {
                pendingImeChars.addLast(typed);
                if (!imeFlushScheduled) {
                    imeFlushScheduled = true;
                    inputHandler.post(flushImeChars);
                }
            }
        }
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        int key = glfwKey(event.getKeyCode());
        int mods = (event.isShiftPressed() ? 1 : 0) | (event.isCtrlPressed() ? 2 : 0) | (event.isAltPressed() ? 4 : 0);
        int action = !down ? 0 : event.getRepeatCount() > 0 ? 2 : 1;  // GLFW release / press / repeat
        if (key != 0) nativeKey(key, action, mods);
        if (down && !event.isCtrlPressed()) {
            int typed = event.getUnicodeChar();
            if (typed >= 32) nativeChar(typed);
        }
        if (key != 0 || event.getUnicodeChar() >= 32) return true;
        return super.dispatchKeyEvent(event);  // volume and the like stay the system's
    }

    private static int glfwKey(int code) {
        if (code >= KeyEvent.KEYCODE_A && code <= KeyEvent.KEYCODE_Z) return 65 + (code - KeyEvent.KEYCODE_A);
        if (code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9) return 48 + (code - KeyEvent.KEYCODE_0);
        if (code >= KeyEvent.KEYCODE_F1 && code <= KeyEvent.KEYCODE_F12) return 290 + (code - KeyEvent.KEYCODE_F1);
        switch (code) {
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE: return 256;
            case KeyEvent.KEYCODE_ENTER: return 257;
            case KeyEvent.KEYCODE_TAB: return 258;
            case KeyEvent.KEYCODE_DEL: return 259;
            case KeyEvent.KEYCODE_FORWARD_DEL: return 261;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 262;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 263;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 264;
            case KeyEvent.KEYCODE_DPAD_UP: return 265;
            case KeyEvent.KEYCODE_SPACE: return 32;
            case KeyEvent.KEYCODE_SLASH: return 47;
            case KeyEvent.KEYCODE_SHIFT_LEFT: return 340;
            case KeyEvent.KEYCODE_CTRL_LEFT: return 341;
            case KeyEvent.KEYCODE_ALT_LEFT: return 342;
            case KeyEvent.KEYCODE_SHIFT_RIGHT: return 344;
            case KeyEvent.KEYCODE_CTRL_RIGHT: return 345;
            default: return 0;
        }
    }

    // ---- called by the native side, from the game's thread ----

    void showKeyboard(byte[] show) {
        boolean wanted = show.length > 0;
        runOnUiThread(() -> {
            InputMethodManager keyboard = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
            screen.requestFocus();
            if (wanted) keyboard.showSoftInput(screen, 0);
            else keyboard.hideSoftInputFromWindow(screen.getWindowToken(), 0);
        });
    }

    void openUrl(byte[] url) {
        String address = new String(url, StandardCharsets.UTF_8);
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(address)));
            } catch (ActivityNotFoundException e) {
                // no browser
            }
        });
    }

    void setClipboard(byte[] text) {
        ClipboardManager clipboard = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
        clipboard.setPrimaryClip(ClipData.newPlainText("Btelcon New", new String(text, StandardCharsets.UTF_8)));
    }

    byte[] getClipboard() {
        ClipboardManager clipboard = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
        ClipData clip = clipboard.getPrimaryClip();
        CharSequence text = clip != null && clip.getItemCount() > 0 ? clip.getItemAt(0).coerceToText(this) : null;
        return LauncherActivity.utf8(text != null ? text.toString() : "");
    }

    void showError(byte[] message) {
        error = new String(message, StandardCharsets.UTF_8);
    }
}
