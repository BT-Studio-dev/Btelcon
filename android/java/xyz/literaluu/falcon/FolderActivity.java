package xyz.literaluu.falcon;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

/** A small, private file browser for the launcher's and game's folder buttons. Android file URIs cannot reliably open app-private folders. */
public final class FolderActivity extends Activity {
    static final String EXTRA_PATH = "path";
    static final String EXTRA_WHICH = "which";

    private File root;
    private File current;
    private TextView pathView;
    private ListView list;
    private final List<File> entries = new ArrayList<>();

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        setTitle("Btelcon files");
        try {
            root = getFilesDir().getCanonicalFile();
        } catch (IOException e) {
            root = getFilesDir().getAbsoluteFile();
        }
        current = root;
        String requested = getIntent().getStringExtra(EXTRA_PATH);
        if (requested != null && !requested.isEmpty()) {
            File candidate = new File(requested).getAbsoluteFile();
            if (isInsideRoot(candidate)) current = candidate;
        }

        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = Math.round(16 * getResources().getDisplayMetrics().density);
        content.setPadding(padding, padding, padding, padding);
        pathView = new TextView(this);
        pathView.setTextIsSelectable(true);
        pathView.setPadding(0, 0, 0, padding);
        content.addView(pathView, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        list = new ListView(this);
        content.addView(list, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1.0f));
        Button select = new Button(this);
        select.setText("Select this folder");
        select.setOnClickListener(view -> selectCurrent());
        content.addView(select, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        setContentView(content);
        list.setOnItemClickListener((parent, view, position, id) -> open(entries.get(position)));
        show(current);
    }

    private boolean isInsideRoot(File file) {
        try {
            String rootPath = root.getCanonicalPath();
            String path = file.getCanonicalPath();
            return path.equals(rootPath) || path.startsWith(rootPath + File.separator);
        } catch (IOException e) {
            return false;
        }
    }

    private void show(File directory) {
        if (directory == null) directory = root;
        try {
            directory = directory.getCanonicalFile();
        } catch (IOException e) {
            directory = root;
        }
        if (!directory.isDirectory() || !isInsideRoot(directory)) directory = root;
        current = directory;
        pathView.setText(current.getAbsolutePath());
        entries.clear();
        List<String> labels = new ArrayList<>();
        if (!current.equals(root)) {
            entries.add(current.getParentFile());
            labels.add("../");
        }
        File[] files = current.listFiles();
        if (files == null) {
            Toast.makeText(this, "This folder cannot be read", Toast.LENGTH_SHORT).show();
            return;
        }
        Arrays.sort(files, Comparator.comparing((File file) -> file.isDirectory() ? 0 : 1)
                .thenComparing(file -> file.getName().toLowerCase(Locale.ROOT)));
        for (File file : files) {
            entries.add(file);
            labels.add(file.getName() + (file.isDirectory() ? "/" : ""));
        }
        list.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_list_item_1, labels));
    }

    private void selectCurrent() {
        if (current == null) return;
        Intent result = new Intent();
        result.putExtra(EXTRA_PATH, current.getAbsolutePath());
        result.putExtra(EXTRA_WHICH, getIntent().getStringExtra(EXTRA_WHICH));
        setResult(RESULT_OK, result);
        finish();
    }

    private void open(File file) {
        if (file == null) return;
        if (file.isDirectory()) {
            show(file);
            return;
        }
        new AlertDialog.Builder(this)
                .setTitle(file.getName())
                .setMessage(file.length() + " bytes")
                .setPositiveButton("OK", null)
                .show();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (current != null && !current.equals(root) && current.getParentFile() != null && isInsideRoot(current.getParentFile())) {
            show(current.getParentFile());
        } else {
            super.onBackPressed();
        }
    }
}
