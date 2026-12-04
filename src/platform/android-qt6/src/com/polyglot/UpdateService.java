package com.polyglot;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

/**
 * 升级包下载期间的前台服务 + PARTIAL_WAKE_LOCK。
 *
 * 为什么需要它：下载是在后台跑的，用户点完「下载更新」很可能直接切走甚至锁屏。
 * ColorOS / OPPO 这类 ROM 会把没有前台服务的后台进程冻结（OplusHansManager，
 * scene: LcdOff），CPU 睡眠后网络回调不再到达，1 MiB 的分块请求就会等到
 * kChunkTimeoutMs 超时 —— 表现就是「切后台下载就停」。PlaybackService 对播放
 * 用同一套办法（mediaPlayback 前台服务 + WakeLock），这里换成 dataSync 类型。
 *
 * 与播放服务的区别：
 *   · 类型是 FOREGROUND_SERVICE_TYPE_DATA_SYNC（Android 14 起必须带类型，
 *     且清单要声明 FOREGROUND_SERVICE_DATA_SYNC 权限）；
 *   · 只有一根「正在下载更新」的通知，进度文字由 C++ 更新；
 *   · 下载结束 / 失败 / 取消都必须 stop()，否则通知会一直挂着。
 */
public class UpdateService extends Service {
    private static final String TAG = "FuruiUpdate";
    private static final String CHANNEL_ID = "furui_update";
    private static final int NOTIFICATION_ID = 1010502;

    private static volatile UpdateService sInstance;
    // onCreate 是异步的：C++ 可能先 start() 再 update()，状态先存静态副本。
    private static volatile String sText = "";
    private static volatile int sPercent = -1;

    private NotificationManager mNotificationManager;
    private PowerManager.WakeLock mWakeLock;

    /** 开始（或复用）下载前台服务。重复调用无副作用。 */
    public static void start(Context ctx, String text, int percent) {
        setStatus(text, percent);
        if (ctx == null)
            return;
        try {
            Intent intent = new Intent(ctx, UpdateService.class);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)
                ctx.startForegroundService(intent);
            else
                ctx.startService(intent);
        } catch (Throwable t) {
            // 少数 ROM 会拒绝后台启动前台服务；下载本身仍可继续，不致命。
            Log.w(TAG, "start failed", t);
        }
        UpdateService service = sInstance;
        if (service != null)
            service.refresh();
    }

    /** 进度变化时刷新通知文字（percent < 0 表示总量未知）。 */
    public static void setStatus(String text, int percent) {
        sText = text == null ? "" : text;
        sPercent = percent;
        UpdateService service = sInstance;
        if (service != null)
            service.refresh();
    }

    /** 下载结束/失败/取消：收起通知并退出服务、释放 WakeLock。 */
    public static void stop(Context ctx) {
        sText = "";
        sPercent = -1;
        if (ctx != null) {
            try {
                ctx.stopService(new Intent(ctx, UpdateService.class));
            } catch (Throwable t) {
                Log.w(TAG, "stop failed", t);
            }
        }
        UpdateService service = sInstance;
        if (service != null)
            service.shutdown();
    }

    @Override
    public void onCreate() {
        super.onCreate();
        sInstance = this;
        mNotificationManager = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        createChannel();

        // Android 14（targetSdk 34）要求 startForeground 在 onCreate 后 5 秒内完成，
        // 且必须带与清单一致的类型，否则抛 MissingForegroundServiceTypeException。
        Notification notification = buildNotification();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(NOTIFICATION_ID, notification,
                    android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        } else {
            startForeground(NOTIFICATION_ID, notification);
        }
        acquireWakeLock();
        Log.i(TAG, "foreground service started, text=" + sText);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        refresh();
        return START_NOT_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onDestroy() {
        shutdown();
        super.onDestroy();
    }

    private void refresh() {
        if (mNotificationManager == null)
            return;
        try {
            mNotificationManager.notify(NOTIFICATION_ID, buildNotification());
        } catch (Throwable t) {
            Log.w(TAG, "notify failed", t);
        }
    }

    private void acquireWakeLock() {
        try {
            if (mWakeLock == null) {
                PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
                if (pm != null) {
                    mWakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,
                            "FuruiFrench:update");
                    mWakeLock.setReferenceCounted(false);
                }
            }
            if (mWakeLock != null && !mWakeLock.isHeld())
                mWakeLock.acquire();
        } catch (Throwable t) {
            Log.w(TAG, "wake lock failed", t);
        }
    }

    private Notification buildNotification() {
        Notification.Builder builder = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? new Notification.Builder(this, CHANNEL_ID)
                : new Notification.Builder(this);
        String text = sText.isEmpty() ? "正在下载更新包…" : sText;
        builder.setSmallIcon(android.R.drawable.stat_sys_download)
                .setContentTitle("福瑞外语 · 正在下载更新")
                .setContentText(text)
                .setContentIntent(launchAppIntent())
                .setOnlyAlertOnce(true)
                .setShowWhen(false)
                .setOngoing(true)
                .setVisibility(Notification.VISIBILITY_PUBLIC);
        if (sPercent >= 0 && sPercent <= 100)
            builder.setProgress(100, sPercent, false);
        else
            builder.setProgress(0, 0, true);
        return builder.build();
    }

    private void createChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O || mNotificationManager == null)
            return;
        NotificationChannel channel = new NotificationChannel(CHANNEL_ID, "更新下载",
                NotificationManager.IMPORTANCE_LOW);
        channel.setDescription("下载应用更新包时的后台保活通知");
        channel.setShowBadge(false);
        mNotificationManager.createNotificationChannel(channel);
    }

    private PendingIntent launchAppIntent() {
        Intent intent = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (intent == null)
            return null;
        intent.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        int flags = Build.VERSION.SDK_INT >= Build.VERSION_CODES.M
                ? PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
                : PendingIntent.FLAG_UPDATE_CURRENT;
        return PendingIntent.getActivity(this, 0, intent, flags);
    }

    private void shutdown() {
        if (mWakeLock != null) {
            try {
                if (mWakeLock.isHeld())
                    mWakeLock.release();
            } catch (Throwable ignored) {
            }
            mWakeLock = null;
        }
        if (mNotificationManager != null) {
            try {
                mNotificationManager.cancel(NOTIFICATION_ID);
            } catch (Throwable ignored) {
            }
        }
        sInstance = null;
    }
}
