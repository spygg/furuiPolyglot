package com.polyglot;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * 本地文本导入：走系统文件选择器（Storage Access Framework），
 * 把选中的 txt/md 复制到应用私有缓存目录，再把落盘路径回调给 Qt。
 *
 * 为什么不用 Qt 的 FileDialog：SAF 返回的是 content:// 流，QFile 打不开；
 * 这里用 ContentResolver 读流自己落地，路径交给 C++ 按普通文件解析，
 * 与桌面端「打开本地文件」走同一条导入链路。
 */
public class BookPicker {
    private static final String TAG = "FuruiBookPicker";
    private static final int REQUEST_CODE = 4711;

    /** 由 C++（PlatformBridge::install）注册。 */
    private static native void nativeBookPicked(String path);

    public static void pick(Context context) {
        if (!(context instanceof Activity)) {
            Log.w(TAG, "context is not an Activity, cannot pick");
            return;
        }
        final Activity activity = (Activity) context;
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        // 部分文件管理器把 txt 报成 octet-stream，索性放行常见文本类型
        intent.putExtra(Intent.EXTRA_MIME_TYPES,
                new String[] { "text/plain", "text/*", "application/octet-stream" });
        try {
            activity.startActivityForResult(intent, REQUEST_CODE);
        } catch (Exception e) {
            Log.e(TAG, "startActivityForResult failed", e);
        }
    }

    /** 由 FuruiActivity.onActivityResult 转发；返回 true 表示本次结果已被消费。 */
    public static boolean handleResult(Activity activity, int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_CODE)
            return false;
        if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) {
            Log.i(TAG, "picker cancelled");
            return true;
        }
        final Uri uri = data.getData();
        try (InputStream in = activity.getContentResolver().openInputStream(uri)) {
            if (in == null) {
                Log.w(TAG, "openInputStream returned null");
                return true;
            }
            String name = displayName(activity, uri);
            File dir = new File(activity.getCacheDir(), "import");
            if (!dir.exists() && !dir.mkdirs())
                Log.w(TAG, "mkdirs failed: " + dir);

            File out = new File(dir, name);
            try (OutputStream os = new FileOutputStream(out)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0)
                    os.write(buf, 0, n);
            }
            Log.i(TAG, "copied " + out.length() + " bytes -> " + out.getAbsolutePath());
            nativeBookPicked(out.getAbsolutePath());
        } catch (Throwable t) {
            Log.e(TAG, "copy failed", t);
        }
        return true;
    }

    /** 取系统显示的文件名（用于书名），失败退回 book.txt。 */
    private static String displayName(Context context, Uri uri) {
        String name = "book.txt";
        Cursor cursor = null;
        try {
            cursor = context.getContentResolver()
                    .query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null);
            if (cursor != null && cursor.moveToFirst()) {
                int idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) {
                    String raw = cursor.getString(idx);
                    if (raw != null && !raw.trim().isEmpty())
                        name = raw.trim();
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "query display name failed", e);
        } finally {
            if (cursor != null)
                cursor.close();
        }
        // 去掉路径分隔等非法字符；保持扩展名，C++ 用 baseName 当书名
        name = name.replace('/', '_').replace('\\', '_');
        if (name.length() > 80)
            name = name.substring(0, 80);
        if (!name.contains("."))
            name = name + ".txt";
        return name;
    }
}
