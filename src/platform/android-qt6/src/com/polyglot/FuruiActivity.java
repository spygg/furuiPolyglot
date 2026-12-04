package com.polyglot;

import android.Manifest;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtActivity;

/**
 * 全面屏（edge-to-edge）设置：
 *   · 内容画到状态栏/刘海下面，状态栏与导航栏透明；
 *   · 状态栏/刘海、底部手势条高度回传给 QML，由 QML 给 header 与底部导航留白。
 *
 * 注意时机：Qt 会在 onCreate/onStart 里重新应用窗口属性，只在 onCreate 调用
 * decorFitsSystemWindows(false) 会被覆盖（实测窗口仍是 app=720x1516、
 * cutoutMode=never）。因此 onPostResume 里再补一次，那时 Qt 的初始化已经结束。
 *
 * 软键盘：本应用只有顶部搜索框需要输入，输入法覆盖底部不影响输入，
 * 因此关闭 decorFits 不会造成"输入框被键盘挡住"。
 */
public class FuruiActivity extends QtActivity {
    private static final String TAG = "FuruiActivity";

    @Override
    public void onCreate(Bundle savedInstanceState) {
        // 排障用：--ez no_edge true 强制走「非全面屏」窗口形态（系统把窗口 fit 到系统栏之间）
        SystemUi.sDebugNoEdge = getIntent() != null
                && getIntent().getBooleanExtra("no_edge", false);
        // 必须早于 super.onCreate()：Qt 在那里面就要读窗口尺寸建 surface。
        SystemUi.prepare(this);
        super.onCreate(savedInstanceState);
        SystemUi.setup(this);

        // Android 13+ 前台服务通知需要用户授权；不授权服务仍能运行（进程不被
        // 冻结），只是通知栏/锁屏看不到卡片。首次启动问一次即可。
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                        != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, 1001);
        }
    }

    @Override
    protected void onPostResume() {
        super.onPostResume();
        SystemUi.setup(this);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus)
            SystemUi.setup(this);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        // 本地名著导入：BookPicker 把选中的文件复制到私有目录后回调 Qt。
        // 先自己消费，再交给父类（QtActivity 也要分发到 Qt 的其它请求码）。
        BookPicker.handleResult(this, requestCode, resultCode, data);
        super.onActivityResult(requestCode, resultCode, data);
    }
}
