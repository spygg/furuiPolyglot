package com.polyglot;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.media.AudioAttributes;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.util.Log;

/**
 * 音频焦点 + 拔耳机暂停（参照福瑞音乐 MediaSessionService 的做法）。
 *
 * Qt6 的 QMediaPlayer 不会自己向系统申请音频焦点，后果是：
 *   · 别的应用开始放音（视频、音乐、导航、来电）时，本应用还在继续播，两个声音叠在一起；
 *   · 拔出耳机/断开蓝牙时，声音会突然切到外放。
 *
 * 这里只做两件事：
 *   1) 播放时申请 AUDIOFOCUS_GAIN，被抢占时按类型回调 C++（暂停 / 压低音量）；
 *   2) 监听 ACTION_AUDIO_BECOMING_NOISY，拔耳机立即暂停。
 *
 * 事件码与 C++ PlatformBridge::AudioEvent 一一对应。
 */
public class AudioFocusHelper {
    private static final String TAG = "FuruiAudio";

    public static final int EVENT_LOSS = 1;            // 永久丢失：暂停，不自动续播
    public static final int EVENT_LOSS_TRANSIENT = 2;  // 来电等：暂停，焦点回来续播
    public static final int EVENT_DUCK = 3;            // 导航播报：压低音量
    public static final int EVENT_UNDUCK = 4;          // 恢复音量
    public static final int EVENT_GAIN = 5;            // 重新获得焦点
    public static final int EVENT_NOISY = 6;           // 拔耳机/断开蓝牙：暂停
    public static final int EVENT_BT_AUDIO_ON = 7;     // 蓝牙音频设备接入：切到蓝牙
    public static final int EVENT_BT_AUDIO_OFF = 8;    // 蓝牙音频设备断开：切回外放

    private static native void nativeAudioEvent(int event);

    private static AudioManager sAudioManager;
    private static AudioFocusRequest sFocusRequest;
    private static boolean sFocused = false;
    private static BroadcastReceiver sNoisyReceiver;
    // 当前是否已有蓝牙音频输出（A2DP / BLE 耳机 / 蓝牙 SCO）。
    private static boolean sBtAudioOn = false;
    private static AudioDeviceCallback sDeviceCallback;

    // 用 AudioDeviceCallback 监听输出设备变化，比 BluetoothA2dp 广播更可靠：
    // 不需要 BLUETOOTH_CONNECT 运行时权限，且 BLE 耳机 / 蓝牙音箱同样覆盖。
    private static final AudioDeviceCallback DEVICE_CALLBACK = new AudioDeviceCallback() {
        @Override
        public void onAudioDevicesAdded(AudioDeviceInfo[] added) {
            if (hasBluetoothOutput()) {
                if (!sBtAudioOn) {
                    sBtAudioOn = true;
                    Log.i(TAG, "bluetooth audio device connected");
                    send(EVENT_BT_AUDIO_ON);
                }
            }
        }

        @Override
        public void onAudioDevicesRemoved(AudioDeviceInfo[] removed) {
            if (!hasBluetoothOutput() && sBtAudioOn) {
                sBtAudioOn = false;
                Log.i(TAG, "bluetooth audio device disconnected");
                send(EVENT_BT_AUDIO_OFF);
            }
        }

        private boolean hasBluetoothOutput() {
            if (sAudioManager == null)
                return false;
            AudioDeviceInfo[] outs = sAudioManager.getDevices(AudioManager.GET_DEVICES_OUTPUTS);
            for (AudioDeviceInfo d : outs) {
                int t = d.getType();
                if (t == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP
                        || t == AudioDeviceInfo.TYPE_BLUETOOTH_SCO
                        || (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S
                            && t == AudioDeviceInfo.TYPE_BLE_HEADSET)) {
                    return true;
                }
            }
            return false;
        }
    };

    private static final AudioManager.OnAudioFocusChangeListener LISTENER =
            new AudioManager.OnAudioFocusChangeListener() {
                @Override
                public void onAudioFocusChange(int change) {
                    switch (change) {
                        case AudioManager.AUDIOFOCUS_LOSS:
                            sFocused = false;
                            send(EVENT_LOSS);
                            abandon();
                            break;
                        case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
                            sFocused = false;
                            send(EVENT_LOSS_TRANSIENT);
                            break;
                        case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK:
                            send(EVENT_DUCK);
                            break;
                        case AudioManager.AUDIOFOCUS_GAIN:
                            sFocused = true;
                            send(EVENT_UNDUCK);
                            send(EVENT_GAIN);
                            break;
                        default:
                            break;
                    }
                }
            };

    /** 开始播放时调用；重复调用无副作用。 */
    public static void acquire(Context ctx) {
        if (ctx == null)
            return;
        Context app = ctx.getApplicationContext();
        if (sAudioManager == null)
            sAudioManager = (AudioManager) app.getSystemService(Context.AUDIO_SERVICE);
        if (sAudioManager == null)
            return;

        if (sFocused)
            return;
        int result;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            if (sFocusRequest == null) {
                sFocusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                        .setAudioAttributes(new AudioAttributes.Builder()
                                .setUsage(AudioAttributes.USAGE_MEDIA)
                                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                                .build())
                        .setWillPauseWhenDucked(false)
                        .setOnAudioFocusChangeListener(LISTENER)
                        .build();
            }
            result = sAudioManager.requestAudioFocus(sFocusRequest);
        } else {
            result = sAudioManager.requestAudioFocus(LISTENER, AudioManager.STREAM_MUSIC,
                    AudioManager.AUDIOFOCUS_GAIN);
        }
        sFocused = result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
        registerNoisyReceiver(app);
    }

    /** 暂停/停止/退出播放时调用，把焦点还给系统。 */
    public static void release(Context ctx) {
        abandon();
        unregisterNoisyReceiver(ctx == null ? null : ctx.getApplicationContext());
    }

    /**
     * 应用启动时调用一次：立即探测当前是否已有蓝牙音频设备（连接早于播放的情况），
     * 并注册设备监听，让「播放中途连接蓝牙」也能收到事件。与音频焦点解耦，
     * 因为用户在没播放时连上蓝牙、随后点播放也应走蓝牙。
     */
    public static void init(Context ctx) {
        if (ctx == null)
            return;
        Context app = ctx.getApplicationContext();
        if (sAudioManager == null)
            sAudioManager = (AudioManager) app.getSystemService(Context.AUDIO_SERVICE);
        if (sAudioManager == null)
            return;
        registerDeviceCallback(app);
        boolean on = false;
        for (AudioDeviceInfo d : sAudioManager.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            int t = d.getType();
            if (t == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP
                    || t == AudioDeviceInfo.TYPE_BLUETOOTH_SCO
                    || (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S
                        && t == AudioDeviceInfo.TYPE_BLE_HEADSET)) {
                on = true;
                break;
            }
        }
        sBtAudioOn = on;
        Log.i(TAG, "init: bluetooth audio output = " + on);
    }

    /** C++/QML 查询当前蓝牙音频输出状态。 */
    public static boolean isBluetoothAudioOn() {
        return sBtAudioOn;
    }

    private static void registerDeviceCallback(Context app) {
        if (app == null || sDeviceCallback != null)
            return;
        try {
            sAudioManager.registerAudioDeviceCallback(DEVICE_CALLBACK, null);
            sDeviceCallback = DEVICE_CALLBACK;
        } catch (Throwable t) {
            Log.w(TAG, "register audio device callback failed", t);
        }
    }

    private static void abandon() {
        if (sAudioManager == null)
            return;
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                if (sFocusRequest != null)
                    sAudioManager.abandonAudioFocusRequest(sFocusRequest);
            } else {
                sAudioManager.abandonAudioFocus(LISTENER);
            }
        } catch (Throwable t) {
            Log.w(TAG, "abandon focus failed", t);
        }
        sFocused = false;
    }

    private static void registerNoisyReceiver(Context app) {
        if (app == null || sNoisyReceiver != null)
            return;
        sNoisyReceiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction()))
                    send(EVENT_NOISY);
            }
        };
        IntentFilter filter = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
                app.registerReceiver(sNoisyReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
            else
                app.registerReceiver(sNoisyReceiver, filter);
        } catch (Throwable t) {
            Log.w(TAG, "register noisy receiver failed", t);
            sNoisyReceiver = null;
        }
    }

    private static void unregisterNoisyReceiver(Context app) {
        if (app == null || sNoisyReceiver == null)
            return;
        try {
            app.unregisterReceiver(sNoisyReceiver);
        } catch (Throwable ignored) {
        }
        sNoisyReceiver = null;
    }

    private static void send(int event) {
        try {
            nativeAudioEvent(event);
        } catch (Throwable t) {
            Log.w(TAG, "native event failed: " + event, t);
        }
    }
}
