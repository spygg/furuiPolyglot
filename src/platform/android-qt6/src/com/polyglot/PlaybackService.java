package com.polyglot;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.TrafficStats;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;
import java.util.Locale;

/**
 * 播放前台服务 + 系统 MediaSession。
 *
 * 为什么需要它：ColorOS/OPPO 在锁屏后会做两件事——
 *   1) OplusHansManager 把普通后台进程直接冻结（scene: LcdOff），
 *      Qt 事件循环停摆，直播流约 2~3 分钟后断掉；
 *   2) AudioHardening 把没有前台服务的后台播放静音。
 * 真机日志（PLU110 / Android 14）两者都出现过。把播放期间的生命周期挂到
 * mediaPlayback 前台服务上，系统才会把进程当作「正在播放的媒体应用」，
 * 同时锁屏/通知栏也能看到媒体卡片。
 *
 * 另外持一个 PARTIAL_WAKE_LOCK：熄屏后 CPU 不会被立刻挂起，直播的网络
 * 读包与解码线程能继续跑（暂停/停止时立即释放，不会后台偷电）。
 *
 * 控制指令通过 JNI 回传 C++（PlatformBridge::handleMediaCommand），由 QML
 * 的 MediaPlayer 真正执行，和界面上的播放/暂停按钮走同一套逻辑。
 */
public class PlaybackService extends Service {
    private static final String TAG = "FuruiPlayback";
    private static final String CHANNEL_ID = "furui_playback";
    private static final int NOTIFICATION_ID = 1010501;

    // 与 PlatformBridge::MediaCommand 一一对应
    public static final int CMD_PLAY = 1;
    public static final int CMD_PAUSE = 2;
    public static final int CMD_STOP = 3;

    private static final String ACTION_PLAY = "com.polyglot.action.PLAY";
    private static final String ACTION_PAUSE = "com.polyglot.action.PAUSE";
    private static final String ACTION_STOP = "com.polyglot.action.STOP";

    private static native void nativePlaybackCommand(int command);

    private static volatile PlaybackService sInstance;
    // 服务 onCreate 是异步的，C++ 可能先 start() 再 update*()，所以状态同时
    // 存一份静态副本，onCreate 时用它构建第一份通知。
    private static volatile String sTitle = "";
    private static volatile String sSubtitle = "";
    private static volatile boolean sPlaying = false;
    private static volatile long sPosition = 0;

    // ---- 灵动岛（系统媒体面板）显示 ----
    // 直播没有总时长，MediaSession 若不设 METADATA_KEY_DURATION，系统就把
    // 时间渲染成 "--:--"。这里改用「已播时长」同时填 position/duration：
    // 左边=右边=已播时长，进度条常满，直观表达"已直播多久"。
    // QML 只在暂停时推 position，播放中不会更新，所以时长必须在服务里自己
    // 按 elapsedRealtime 累计（sElapsedBase + 本次续播增量）。
    private static volatile long sElapsedBase = 0;   // 已累计的播放毫秒（暂停时定格）
    private static volatile long sResumeRt = 0;      // 本次开始/续播的 elapsedRealtime
    private static volatile String sNetText = "";    // 采样到的下行速率文本
    private static volatile long sLastRxBytes = -1;  // 上次采样的 UID 累计接收字节
    private static volatile long sLastRxRt = 0;

    private MediaSession mSession;
    private NotificationManager mNotificationManager;
    private PowerManager.WakeLock mWakeLock;
    private Handler mTickHandler;
    private Runnable mTick;

    /** 当前已播时长（毫秒）：累计基准 + 本次续播的真实时间增量。 */
    private static long elapsedMs() {
        return sElapsedBase + (sPlaying
                ? Math.max(0, SystemClock.elapsedRealtime() - sResumeRt) : 0);
    }

    /** 重置计时与网速采样（换台/重新起播时调用）。 */
    private static void resetProgress() {
        sElapsedBase = 0;
        sResumeRt = SystemClock.elapsedRealtime();
        sPosition = 0;
        sNetText = "";
        sLastRxBytes = -1;
        sLastRxRt = 0;
    }

    /** 播放状态切换：暂停时把本次增量并入基准，续播时重置起点。 */
    private static void applyPlaying(boolean playing) {
        if (playing == sPlaying)
            return;
        final long now = SystemClock.elapsedRealtime();
        if (playing) {
            sResumeRt = now;
        } else {
            sElapsedBase += Math.max(0, now - sResumeRt);
        }
        sPlaying = playing;
    }

    /** 开始（或复用）前台服务，并标记为正在播放。重复调用无副作用。 */
    public static void start(Context ctx, String title, String subtitle) {
        final String newTitle = title == null ? "" : title;
        final String newSub = subtitle == null ? "" : subtitle;
        // 换台/重新起播才归零；同节目恢复播放只重置续播起点，不清空已播时长。
        final boolean newStream = sInstance == null || !newTitle.equals(sTitle);
        sTitle = newTitle;
        sSubtitle = newSub;
        if (newStream)
            resetProgress();
        applyPlaying(true);
        if (ctx == null)
            return;
        try {
            Intent intent = new Intent(ctx, PlaybackService.class);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)
                ctx.startForegroundService(intent);
            else
                ctx.startService(intent);
        } catch (Throwable t) {
            // 部分 ROM 会拒绝后台启动前台服务；应用内播放仍可继续，不致命。
            Log.w(TAG, "start failed", t);
        }
        PlaybackService service = sInstance;
        if (service != null)
            service.refresh();
    }

    /** 播放状态/进度变化时调用（暂停、续播、缓冲）。 */
    public static void update(boolean playing, long position) {
        applyPlaying(playing);
        sPosition = Math.max(0, position);
        PlaybackService service = sInstance;
        if (service != null)
            service.refresh();
    }

    /** 主动停止播放（关闭电台/视频）时收起通知并退出服务。 */
    public static void stop(Context ctx) {
        sPlaying = false;
        sTitle = "";
        sSubtitle = "";
        sPosition = 0;
        if (ctx != null) {
            try {
                ctx.stopService(new Intent(ctx, PlaybackService.class));
            } catch (Throwable t) {
                Log.w(TAG, "stop failed", t);
            }
        }
        PlaybackService service = sInstance;
        if (service != null)
            service.shutdown();
    }

    @Override
    public void onCreate() {
        super.onCreate();
        sInstance = this;
        mNotificationManager = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        createChannel();

        mSession = new MediaSession(this, "FuruiFrench");
        mSession.setFlags(MediaSession.FLAG_HANDLES_MEDIA_BUTTONS
                | MediaSession.FLAG_HANDLES_TRANSPORT_CONTROLS);
        mSession.setCallback(new MediaSession.Callback() {
            @Override
            public void onPlay() { sendCommand(CMD_PLAY); }

            @Override
            public void onPause() { sendCommand(CMD_PAUSE); }

            @Override
            public void onStop() { sendCommand(CMD_STOP); }
        });
        mSession.setSessionActivity(launchAppIntent());
        mSession.setActive(true);

        // Android 14（targetSdk 34）要求 startForeground 在 onCreate 后 5 秒内
        // 完成，并且带 mediaPlayback 类型，否则抛 ForegroundServiceStartNotAllowed
        // 或 MissingForegroundServiceTypeException。
        Notification notification = buildNotification();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(NOTIFICATION_ID, notification,
                    android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        } else {
            startForeground(NOTIFICATION_ID, notification);
        }

        pushSessionState();
        updateWakeLock();
        startTick();
        Log.i(TAG, "foreground service started, playing=" + sPlaying + " title=" + sTitle);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String action = intent == null ? null : intent.getAction();
        if (ACTION_PLAY.equals(action)) {
            applyPlaying(true);
            sendCommand(CMD_PLAY);
        } else if (ACTION_PAUSE.equals(action)) {
            applyPlaying(false);
            sendCommand(CMD_PAUSE);
        } else if (ACTION_STOP.equals(action)) {
            sendCommand(CMD_STOP);
            shutdown();
            return START_NOT_STICKY;
        }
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
        pushSessionState();
        refreshNotification();
        updateWakeLock();
    }

    private void updateWakeLock() {
        try {
            if (sPlaying) {
                if (mWakeLock == null) {
                    PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
                    if (pm != null) {
                        mWakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,
                                "FuruiFrench:playback");
                        mWakeLock.setReferenceCounted(false);
                    }
                }
                if (mWakeLock != null && !mWakeLock.isHeld())
                    mWakeLock.acquire();
            } else if (mWakeLock != null && mWakeLock.isHeld()) {
                mWakeLock.release();
            }
        } catch (Throwable t) {
            Log.w(TAG, "wake lock failed", t);
        }
    }

    private void pushSessionState() {
        if (mSession == null)
            return;
        // 灵动岛/系统媒体面板：直播无总时长时若不给 DURATION，时间会显示
        // "--:--"。这里让左右都显示已播时长、进度条常满，直观表达"已直播多久"。
        final long elapsed = elapsedMs();
        final String artist = sNetText.isEmpty() ? sSubtitle : sSubtitle + " · " + sNetText;
        MediaMetadata metadata = new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE,
                        sTitle.isEmpty() ? "福瑞外语" : sTitle)
                .putString(MediaMetadata.METADATA_KEY_ARTIST, artist)
                .putString(MediaMetadata.METADATA_KEY_ALBUM, "福瑞外语")
                .putLong(MediaMetadata.METADATA_KEY_DURATION, Math.max(1, elapsed))
                .build();
        mSession.setMetadata(metadata);

        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE
                | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP;
        // position 也用已播时长：左侧时间与右侧总时长一致（都等于已播）。
        PlaybackState state = new PlaybackState.Builder()
                .setActions(actions)
                .setState(sPlaying ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_PAUSED,
                        elapsed, sPlaying ? 1.0f : 0.0f)
                .build();
        mSession.setPlaybackState(state);
    }

    /** 采样本应用下行速率，拼进灵动岛副标题（如 "广播直播 · 1.2 Mbps"）。 */
    private void sampleNetSpeed() {
        try {
            final long rx = TrafficStats.getUidRxBytes(Process.myUid());
            final long now = SystemClock.elapsedRealtime();
            if (rx == TrafficStats.UNSUPPORTED || rx < 0) {
                sNetText = "";
                return;
            }
            if (sLastRxBytes >= 0 && now > sLastRxRt) {
                final double kbps = (rx - sLastRxBytes) * 8.0 / (now - sLastRxRt);
                sNetText = kbps >= 1000
                        ? String.format(Locale.US, "%.1f Mbps", kbps / 1000.0)
                        : String.format(Locale.US, "%d Kbps", Math.max(0, Math.round(kbps)));
            }
            sLastRxBytes = rx;
            sLastRxRt = now;
        } catch (Throwable t) {
            sNetText = "";
        }
    }

    /** 每秒刷新：推进已播时长 + 采样网速，让灵动岛时间/网速实时变化。 */
    private void startTick() {
        if (mTickHandler != null)
            return;
        mTickHandler = new Handler(Looper.getMainLooper());
        mTick = new Runnable() {
            @Override
            public void run() {
                if (sPlaying) {
                    sampleNetSpeed();
                    pushSessionState();
                }
                if (mTickHandler != null)
                    mTickHandler.postDelayed(this, 1000);
            }
        };
        mTickHandler.postDelayed(mTick, 1000);
    }

    private void stopTick() {
        if (mTickHandler != null && mTick != null)
            mTickHandler.removeCallbacks(mTick);
        mTickHandler = null;
        mTick = null;
    }

    private void refreshNotification() {
        if (mNotificationManager == null)
            return;
        try {
            mNotificationManager.notify(NOTIFICATION_ID, buildNotification());
        } catch (Throwable t) {
            Log.w(TAG, "notify failed", t);
        }
    }

    private Notification buildNotification() {
        Notification.Builder builder = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? new Notification.Builder(this, CHANNEL_ID)
                : new Notification.Builder(this);
        builder.setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle(sTitle.isEmpty() ? "福瑞外语" : sTitle)
                .setContentText(sSubtitle)
                .setContentIntent(launchAppIntent())
                .setOnlyAlertOnce(true)
                .setShowWhen(false)
                .setOngoing(sPlaying)
                .setVisibility(Notification.VISIBILITY_PUBLIC);

        builder.addAction(new Notification.Action.Builder(
                sPlaying ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play,
                sPlaying ? "暂停" : "播放",
                serviceIntent(sPlaying ? ACTION_PAUSE : ACTION_PLAY)).build());
        builder.addAction(new Notification.Action.Builder(
                android.R.drawable.ic_menu_close_clear_cancel, "停止",
                serviceIntent(ACTION_STOP)).build());

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
            Notification.MediaStyle style = new Notification.MediaStyle()
                    .setMediaSession(mSession == null ? null : mSession.getSessionToken())
                    .setShowActionsInCompactView(0, 1);
            builder.setStyle(style);
        }
        return builder.build();
    }

    private void createChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O || mNotificationManager == null)
            return;
        NotificationChannel channel = new NotificationChannel(CHANNEL_ID, "播放控制",
                NotificationManager.IMPORTANCE_LOW);
        channel.setDescription("锁屏/后台播放控制");
        channel.setShowBadge(false);
        mNotificationManager.createNotificationChannel(channel);
    }

    private PendingIntent launchAppIntent() {
        Intent intent = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (intent == null)
            return null;
        intent.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        return PendingIntent.getActivity(this, 0, intent, pendingFlags());
    }

    private PendingIntent serviceIntent(String action) {
        Intent intent = new Intent(this, PlaybackService.class).setAction(action);
        return PendingIntent.getService(this, action.hashCode(), intent, pendingFlags());
    }

    private static int pendingFlags() {
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.M
                ? PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
                : PendingIntent.FLAG_UPDATE_CURRENT;
    }

    private static void sendCommand(int command) {
        try {
            nativePlaybackCommand(command);
        } catch (Throwable t) {
            // C++ 尚未注册（冷启动早期）时不能让服务崩掉。
            Log.w(TAG, "native command failed: " + command, t);
        }
    }

    private void shutdown() {
        stopTick();
        if (mWakeLock != null) {
            try {
                if (mWakeLock.isHeld())
                    mWakeLock.release();
            } catch (Throwable ignored) {
            }
            mWakeLock = null;
        }
        if (mSession != null) {
            mSession.setActive(false);
            mSession.release();
            mSession = null;
        }
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N)
                stopForeground(STOP_FOREGROUND_REMOVE);
            else
                stopForeground(true);
        } catch (Throwable ignored) {
        }
        if (mNotificationManager != null)
            mNotificationManager.cancel(NOTIFICATION_ID);
        if (sInstance == this)
            sInstance = null;
        stopSelf();
    }
}
