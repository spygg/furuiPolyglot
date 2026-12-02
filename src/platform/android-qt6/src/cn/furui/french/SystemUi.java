package cn.furui.french;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.os.Build;
import android.util.Log;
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
    /** 已挂监听器的 decorView：Activity 重建后要重新挂，否则新窗口的 insets 永远不上报。 */
    private static WeakReference<View> sWatchedDecor = new WeakReference<>(null);

    /**
     * 必须在 Activity.super.onCreate() **之前**调用。
     *
     * Qt 在 super.onCreate() 里就会创建 surface 并读窗口尺寸；如果之后才
     * setDecorFitsSystemWindows(false)，Qt 已经按"非全屏"量好了：surface 被放在
     * 状态栏下方、却仍按整窗高度渲染，结果整页下移一个状态栏高度、底部被导航条压住。
     * 先关掉 decorFits，Qt 才会按 720x1612 的全屏尺寸初始化。
     */
    public static void prepare(Activity activity) {
        if (activity == null || activity.getWindow() == null)
            return;
        Window window = activity.getWindow();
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
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }
    }

    public static void setup(Activity activity) {
        if (activity == null)
            return;
        sActivity = new WeakReference<>(activity);
        Window window = activity.getWindow();
        if (window == null)
            return;

        // 万一有别的组件把它改回 true（Qt 在启动阶段会重设窗口属性），这里再补一次
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
            window.setDecorFitsSystemWindows(false);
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

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            Log.i("FuruiSystemUi", "setup: cutoutMode=" + window.getAttributes().layoutInDisplayCutoutMode
                    + " window=" + window.getDecorView().getWidth() + "x"
                    + window.getDecorView().getHeight());
        }
    }

    /** 状态栏/导航栏图标明暗：浅色主题用深色图标，深色主题用浅色图标。 */
    public static void setLightSystemBars(Context context, boolean light) {
        Activity activity = resolveActivity(context);
        if (activity == null)
            return;
        Window window = activity.getWindow();
        if (window == null)
            return;

        // Qt 6.11 的 Android 渲染面会整体下移一个状态栏高度，状态栏那条区域
        // 实际露出的是 Activity 窗口背景。只切图标明暗不够，深色主题下会留下
        // 一条亮色横条，所以这里把窗口背景/状态栏底色一起刷成主题底色。
        final int bg = light ? 0xFFF5F6FA : 0xFF121316;
        window.setStatusBarColor(bg);
        final View decorView = window.getDecorView();
        decorView.setBackgroundColor(bg);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            applyLightBars(window, light);
            // Qt 在窗口 attach / 页面切换时会重设系统栏外观，延后一帧再补一次。
            decorView.postDelayed(new Runnable() {
                @Override
                public void run() {
                    applyLightBars(activity.getWindow(), light);
                }
            }, 120);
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

    private static void applyLightBars(Window window, boolean light) {
        if (window == null)
            return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = window.getInsetsController();
            if (controller == null)
                return;
            int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                    | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            controller.setSystemBarsAppearance(light ? mask : 0, mask);
        }
    }

    /**
     * 让 Java 重新把当前 insets 回传一次。
     *
     * C++ 注册 nativeInsets 的时机晚于 onCreate，而 onCreate 里第一次上报会抛
     * UnsatisfiedLinkError 被吞掉。注册完成后必须主动触发一次，否则 QML 拿到的
     * 永远是 0，内容仍然会顶到状态栏下面。
     */
    public static void refresh(Context context) {
        final Activity activity = resolveActivity(context);
        if (activity == null || activity.getWindow() == null)
            return;
        final View decor = activity.getWindow().getDecorView();
        decor.post(new Runnable() {
            @Override
            public void run() {
                reportInsets(activity, decor);
            }
        });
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
        final View decor = activity.getWindow().getDecorView();
        if (sListenerInstalled && sWatchedDecor.get() == decor)
            return;
        sListenerInstalled = true;
        sWatchedDecor = new WeakReference<>(decor);
        // 换了窗口就作废旧缓存，否则与上一块屏相同的数值会被当成"没变化"丢掉
        sLastTop = -1;
        sLastBottom = -1;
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
            // 必须用 getInsetsIgnoringVisibility：软键盘弹出时（清单里是 adjustResize）
            // getInsets(systemBars) 的 bottom 会变成 0，收起后也不会再触发一次布局变化，
            // 于是底部安全区停在 0，底栏被顶到系统导航条底下（真机实测可复现）。
            android.graphics.Insets bars = insets.getInsetsIgnoringVisibility(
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
        try {
            nativeInsets(topDp, bottomDp);
        } catch (Throwable ignored) {
            // C++ 尚未注册（冷启动早期）时不要把值记成"已上报"，
            // 否则注册完成后相同的数值会被去重逻辑挡掉，QML 永远收不到。
            return;
        }
        sLastTop = topDp;
        sLastBottom = bottomDp;
    }
}
