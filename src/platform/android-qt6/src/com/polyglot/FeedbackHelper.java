package com.polyglot;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.OpenableColumns;
import android.util.Log;
import android.widget.Toast;

import androidx.core.content.FileProvider;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;

/**
 * 意见反馈：选照片 + 拉起邮件 App 带附件。
 *
 * 照片走 ACTION_GET_CONTENT（相册/文件管理器都能选），复制到私有 cache 目录后
 * 把路径回传 C++；发信走 ACTION_SEND_MULTIPLE，附件用 FileProvider 授权，
 * 否则 Android 7+ 会因 file:// 暴露抛 FileUriExposedException。
 *
 * 清单里的 ${applicationId}.qtprovider 供 FileProvider 使用，
 * res/xml/file_paths.xml 已放开 cache-path，覆盖这里的反馈照片目录。
 */
public class FeedbackHelper {
    private static final String TAG = "FuruiFeedback";
    private static final int REQUEST_PICK = 4713;

    private static native void nativePhotosPicked(String[] paths);

    /** 由 C++（FeedbackBridge::install）注册。 */
    public static void pick(Context context, int maxCount) {
        if (!(context instanceof Activity)) {
            Log.w(TAG, "context is not an Activity, cannot pick");
            return;
        }
        Intent intent = new Intent(Intent.ACTION_GET_CONTENT);
        intent.setType("image/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        try {
            ((Activity) context).startActivityForResult(
                    Intent.createChooser(intent, "选择反馈照片"), REQUEST_PICK);
        } catch (Exception e) {
            Log.e(TAG, "startActivityForResult failed", e);
            Toast.makeText(context, "打不开相册", Toast.LENGTH_SHORT).show();
        }
    }

    /** 由 FuruiActivity.onActivityResult 转发；返回 true 表示本次结果已被消费。 */
    public static boolean handleResult(Activity activity, int requestCode,
                                       int resultCode, Intent data) {
        if (requestCode != REQUEST_PICK)
            return false;
        if (resultCode != Activity.RESULT_OK || data == null) {
            Log.i(TAG, "pick cancelled");
            return true;
        }
        ArrayList<String> paths = new ArrayList<>();
        try {
            File dir = new File(activity.getCacheDir(), "feedback");
            if (!dir.exists() && !dir.mkdirs())
                Log.w(TAG, "mkdirs failed: " + dir);

            if (data.getClipData() != null) {
                int count = Math.min(data.getClipData().getItemCount(), 5);
                for (int i = 0; i < count; i++) {
                    copyToCache(activity, data.getClipData().getItemAt(i).getUri(), dir, paths);
                }
            } else if (data.getData() != null) {
                copyToCache(activity, data.getData(), dir, paths);
            }
        } catch (Throwable t) {
            Log.e(TAG, "copy photos failed", t);
        }
        nativePhotosPicked(paths.toArray(new String[0]));
        return true;
    }

    private static void copyToCache(Activity activity, Uri uri, File dir, ArrayList<String> out) {
        try (InputStream in = activity.getContentResolver().openInputStream(uri)) {
            if (in == null)
                return;
            String name = displayName(activity, uri);
            // 用序号前缀避免同名覆盖 / 非法字符
            File target = new File(dir, out.size() + "_" + name);
            try (OutputStream os = new FileOutputStream(target)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0)
                    os.write(buf, 0, n);
            }
            out.add(target.getAbsolutePath());
            Log.i(TAG, "copied photo " + target.length() + " bytes -> " + target.getAbsolutePath());
        } catch (Throwable t) {
            Log.w(TAG, "copy photo failed", t);
        }
    }

    private static String displayName(Context context, Uri uri) {
        String name = "photo.jpg";
        Cursor cursor = null;
        try {
            cursor = context.getContentResolver().query(uri,
                    new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null);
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
        name = name.replace('/', '_').replace('\\', '_');
        if (name.length() > 60)
            name = name.substring(name.length() - 60);
        return name;
    }

    /** 由 C++ 调用：把正文与附件交给系统邮件 App。返回是否成功拉起。 */
    public static boolean send(Context context, String recipient, String subject,
                               String body, String[] attachments) {
        if (!(context instanceof Activity)) {
            Log.w(TAG, "context is not an Activity, cannot send");
            return false;
        }
        try {
            Intent intent;
            boolean hasAttach = attachments != null && attachments.length > 0;
            if (hasAttach) {
                intent = new Intent(Intent.ACTION_SEND_MULTIPLE);
                intent.setType("message/rfc822");
                ArrayList<Uri> uris = new ArrayList<>();
                String authority = context.getPackageName() + ".qtprovider";
                for (String path : attachments) {
                    if (path == null || path.isEmpty())
                        continue;
                    File file = new File(path);
                    if (!file.exists())
                        continue;
                    uris.add(FileProvider.getUriForFile(context, authority, file));
                }
                if (!uris.isEmpty())
                    intent.putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris);
            } else {
                intent = new Intent(Intent.ACTION_SEND);
                intent.setType("message/rfc822");
            }
            intent.putExtra(Intent.EXTRA_EMAIL, new String[] { recipient });
            intent.putExtra(Intent.EXTRA_SUBJECT, subject);
            intent.putExtra(Intent.EXTRA_TEXT, body);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            ((Activity) context).startActivity(Intent.createChooser(intent, "发送反馈邮件"));
            return true;
        } catch (Throwable t) {
            Log.e(TAG, "send failed", t);
            Toast.makeText(context, "没有可用的邮件应用", Toast.LENGTH_SHORT).show();
            return false;
        }
    }
}
