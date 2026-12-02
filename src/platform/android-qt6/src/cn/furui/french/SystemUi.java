package cn.furui.french;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.os.Build;
import android.view.View;
import android.view.ViewTreeObserver;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import java.lang.ref.WeakReference;

/**
 * 全面屏（edge-to-edge）适配。
 *
 * 问题：默认 decorFitsSystemWindows(true) 时，窗口从状态栏下方开始画，
 * 挖孔屏上就是一条黑色状态栏 + 内容整体下移，看起来"太靠下"。
 *
 * 处理：
 *   · 内容画到状态栏/导航栏下面（setDecorFitsSystemWindows(false)）；
 *   · 状态栏、导航栏全透明，图标明暗跟随主题（setLightSystemBars）；
 *   · 把状态栏/刘海高度、底部导航条高度以 dp 回传给 QML，
 *     由 QML 自己给 header / 底部导航留出安全区（不做双重偏移）。
 *
 * 注意：这里不改 decorView 的 OnApplyWindowInsetsListener —— Qt 的 Android 平台
 * 插件要用它处理输入法；改用全局布局监听读取 root insets，只读不拦截。
 */
public class SystemUi {
    /** QML 侧安全区（单位 dp，与 Qt 的逻辑像素一致）。 */
    private static native void nativeInsets(int topDp, int bottomDp);

    private static boolean sListenerInstalled = false;
    private static int sLastTop = -1;
    private static int sLastBottom = -1;
    /** onCreate 时记下 Activity；C++ 侧传进来的是 Context，不能直接当 Activity 强转。 */
    private static WeakReference<Activity> sActivity = new WeakReference<>(null);

    public static void setup(Activity activity) {
        if (activity == null)
            return;
        sActivity = new WeakReference<>(activity);
        Window window = activity.getWindow();
        if (window == null)
            return;

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false);
        } else {
            window.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        window.clearFlags(WindowManager.LayoutParams.FLAG_TRANSLUCENT_STATUS
                | WindowManager.LayoutParams.FLAG_TRANSLUCENT_NAVIGATION);
        window.setStatusBarColor(Color.TRANSPARENT);
        window.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q)
            window.setNavigationBarContrastEnforced(false);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }

        installInsetsWatcher(activity);
        window.getDecorView().requestApplyInsets();
    }

    /** 状态栏/导航栏图标明暗：浅色主题用深色图标，深色主题用浅色图标。 */
    public static void setLightSystemBars(Context context, boolean light) {
        Activity activity = resolveActivity(context);
        if (activity == null)
            return;
        Window window = activity.getWindow();
        if (window == null)
            return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                controller.setSystemBarsAppearance(light ? mask : 0, mask);
            }
            return;
        }
        View decor = window.getDecorView();
        int flags = decor.getSystemUiVisibility();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            flags = light ? (flags | View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR
                    | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR)
                    : (flags & ~(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR
                    | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR));
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            flags = light ? (flags | View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR)
                    : (flags & ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR);
        }
        decor.setSystemUiVisibility(flags);
    }

    private static Activity resolveActivity(Context context) {
        Activity fromRef = sActivity.get();
        if (fromRef != null)
            return fromRef;
        if (context instanceof Activity)
            return (Activity) context;
        return null;
    }

    private static void installInsetsWatcher(final Activity activity) {
        if (sListenerInstalled)
            return;
        sListenerInstalled = true;
        final View decor = activity.getWindow().getDecorView();
        decor.getViewTreeObserver().addOnGlobalLayoutListener(
                new ViewTreeObserver.OnGlobalLayoutListener() {
                    @Override
                    public void onGlobalLayout() {
                        reportInsets(activity, decor);
                    }
                });
        // 首帧之前 root insets 可能还没准备好，布局完成后再补一次
        decor.post(new Runnable() {
            @Override
            public void run() {
                reportInsets(activity, decor);
            }
        });
    }

    private static void reportInsets(Activity activity, View decor) {
        WindowInsets insets = decor.getRootWindowInsets();
        if (insets == null)
            return;
        int topPx;
        int bottomPx;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            android.graphics.Insets bars = insets.getInsets(
                    WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            topPx = bars.top;
            bottomPx = bars.bottom;
        } else {
            topPx = insets.getSystemWindowInsetTop();
            bottomPx = insets.getSystemWindowInsetBottom();
        }
        float density = activity.getResources().getDisplayMetrics().density;
        if (density <= 0f)
            density = 1f;
        final int topDp = Math.round(topPx / density);
        final int bottomDp = Math.round(bottomPx / density);
        if (topDp == sLastTop && bottomDp == sLastBottom)
            return;
        sLastTop = topDp;
        sLastBottom = bottomDp;
        try {
            nativeInsets(topDp, bottomDp);
        } catch (Throwable ignored) {
            // C++ 尚未注册（冷启动早期）时忽略，布局监听会再次回调
        }
    }
}
