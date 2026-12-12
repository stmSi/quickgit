package local.quickgit.client;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.res.Configuration;
import android.text.InputType;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Toast;
import java.io.*;
import java.net.URL;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentLinkedQueue;
import javax.net.ssl.HttpsURLConnection;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;

public final class QuickGit extends NativeActivity {
    // Credentials live only for this activity. Native code verifies /user before loading any repos.
    private final ConcurrentHashMap<String,String> accounts = new ConcurrentHashMap<>();
    private final ConcurrentLinkedQueue<byte[]> replies = new ConcurrentLinkedQueue<>();

    private void form(String spec) {
        try {
            JSONObject data = new JSONObject(spec);
            String kind = data.getString("kind");
            JSONArray labels = data.getJSONArray("fields");
            LinearLayout form = new LinearLayout(this);
            form.setOrientation(LinearLayout.VERTICAL);
            int pad = (int)(20 * getResources().getDisplayMetrics().density);
            form.setPadding(pad, 0, pad, 0);
            EditText[] fields = new EditText[labels.length()];
            for (int i = 0; i < fields.length; ++i) {
                EditText field = fields[i] = new EditText(this);
                String label = labels.getString(i);
                field.setHint(label);
                boolean secret = kind.equals("account") && i == 1;
                field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS |
                    (secret ? InputType.TYPE_TEXT_VARIATION_PASSWORD :
                    label.equals("Message") ? InputType.TYPE_TEXT_FLAG_MULTI_LINE : 0));
                field.setImportantForAutofill(EditText.IMPORTANT_FOR_AUTOFILL_NO);
                field.setText(data.optString("value"+i));
                form.addView(field);
            }
            ScrollView wrap = new ScrollView(this);
            wrap.addView(form);
            AlertDialog dialog = new AlertDialog.Builder(this).setTitle(data.getString("title"))
                .setMessage(data.optString("hint",null)).setView(wrap)
                .setNegativeButton("Cancel",null).setPositiveButton("Continue",null).create();
            if (kind.equals("account"))
                dialog.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
            dialog.show();
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
                JSONArray result = new JSONArray().put(kind);
                String login = fields[0].getText().toString().trim();
                if (kind.equals("account")) {
                    String token = fields[1].getText().toString().trim();
                    if (!login.matches("[a-zA-Z0-9_-]{1,100}") ||
                        !token.matches("[a-zA-Z0-9_]{0,2047}")) {
                        Toast.makeText(this,"Check the username and token",Toast.LENGTH_SHORT).show();
                        return;
                    }
                    accounts.put(login,token.isEmpty() ? "public" : token);
                    result.put(login);
                } else {
                    for (EditText field : fields) result.put(field.getText().toString());
                }
                replies.offer(result.toString().getBytes(UTF_8));
                dialog.dismiss();
            });
        } catch (JSONException bad) {
            Toast.makeText(this,"Unable to open form",Toast.LENGTH_SHORT).show();
        }
    }

    // One JNI entry point. Send UTF-8 bytes to preserve non-BMP text in comments and filenames.
    public byte[] call(String action, byte[] first, byte[] second, byte[] third) throws Exception {
        String a = new String(first,UTF_8), b = new String(second,UTF_8);
        switch (action) {
        case "poll": return replies.poll();
        case "form": runOnUiThread(() -> form(a)); return null;
        case "copy":
            runOnUiThread(() -> getSystemService(ClipboardManager.class)
                .setPrimaryClip(ClipData.newPlainText("QuickGit",a)));
            return null;
        case "theme": return getPreferences(0).getString("theme","Dark").getBytes(UTF_8);
        case "save": getPreferences(0).edit().putString("theme",a).apply(); return null;
        case "dark": return ((getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                          == Configuration.UI_MODE_NIGHT_YES ? "1" : "0").getBytes(UTF_8);
        case "credential": return accounts.getOrDefault(a,"").getBytes(UTF_8);
        case "remove": accounts.remove(a); return null;
        case "accounts":
            JSONArray list = new JSONArray();
            for (String login : accounts.keySet())
                list.put(new JSONObject().put("login",login).put("public",accounts.get(login).equals("public")));
            return list.toString().getBytes(UTF_8);
        default: return fetch(action,a,b,third);
        }
    }

    private byte[] fetch(String type,String url,String key,byte[] body) throws IOException {
        boolean photo = type.equals("photo");
        HttpsURLConnection con = (HttpsURLConnection)new URL(url).openConnection();
        try {
            con.setInstanceFollowRedirects(photo);
            con.setConnectTimeout(8000);
            con.setReadTimeout(20000);
            con.setRequestProperty("User-Agent","QuickGit/1.0");
            con.setRequestProperty("Accept",photo ? "image/*" : type.equals("raw")
                ? "application/vnd.github.raw+json" : "application/vnd.github+json");
            if (!photo && !key.isEmpty()) con.setRequestProperty("Authorization","Bearer "+key);
            if (body.length > 0) {
                con.setDoOutput(true);
                con.setRequestProperty("Content-Type","application/json");
                try (OutputStream out = con.getOutputStream()) { out.write(body); }
            }
            int status = con.getResponseCode();
            String link = con.getHeaderField("Link");
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            out.write(status >> 8);
            out.write(status);
            out.write(link != null && link.contains("rel=\"next\"") ? 1 : 0);
            try (InputStream in = status >= 400 ? con.getErrorStream() : con.getInputStream()) {
                byte[] buf = new byte[16384];
                int n;
                while (in != null && (n = in.read(buf)) > 0) {
                    if (out.size()+n > (photo ? 524288 : 16777216)+3) throw new IOException();
                    out.write(buf,0,n);
                }
            }
            return out.toByteArray();
        } finally { con.disconnect(); }
    }
}
