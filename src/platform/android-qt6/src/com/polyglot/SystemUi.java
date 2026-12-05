package com.polyglot;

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
    /**
     * QML 侧安全区（单位 dp，与 Qt 的逻辑像素一致）。
     * 四边分别上报：
     *  · top    —— 纯状态栏高度，**不含**挖孔（竖屏挖孔位于状态栏内，并入会补过头）；
     *  · bottom —— 导航条高度（三键导航）/ 手势条高度（全面屏），用 ignoring 口径；
     *  · left/right —— 横屏挖孔的左右安全区（竖屏通常为 0）。
     * 参考福瑞音乐 PlatformAdapter：屏幕类型差异（挖孔/非挖孔、手势/三键导航）
     * 全部由 WindowInsets 原样上报，QML 只补缺的那部分，不做 OEM 反射。
     */
    private static native void nativeInsets(int leftDp, int topDp, int rightDp, int bottomDp);

    private static boolean sListenerInstalled = false;
    private static int sLastLeft = -1;
    private static int sLastTop = -1;
    private static int sLastRight = -1;
    private static int sLastBottom = -1;
    /** 有归零复核在排队，避免过渡期连发多个 postDelayed。 */
    private static boolean sZeroCheckPending = false;
    /** onCreate 时记下 Activity；C++ 侧传进来的是 Context，不能直接当 Activity 强转。 */
    private static WeakReference<Activity> sActivity = new WeakReference<>(null);
    /** 已挂监听器的 decorView：Activity 重建后要重新挂，否则新窗口的 insets 永远不上报。 */
    private static WeakReference<View> sWatchedDecor = new WeakReference<>(null);
    /** QML 视频全屏状态：守卫线程按这个模式重刷窗口属性，防止 Qt 把 immersive 改回去。 */
    private static volatile boolean sVideoFullscreen = false;
    /**
     * 最近一次 C++ 下发的系统栏底色（挖孔区域/状态栏背景，与 QML 报头同色）。
     * onWindowFocusChanged / onPostResume 会反复走 setup()，必须重刷这个值；
     * 旧做法在 setup() 里硬编码置回 TRANSPARENT，挖孔区域就会时黑时白
     * （透明后露出的是窗口默认底色，取决于竞态）。
     * 注意不能用 -1 当「未设置」哨兵：浅色报头 #FFFFFF 的 ARGB 转 jint 恰好是
     * -1，会被误判为未设置（真机实测导致浅色主题挖孔区域回退成错误底色）。
     */
    private static volatile boolean sHasBg = false;
    private static volatile int sLastBg = 0xFFFFFFFF;

    /**
     * 参考 legado / 福瑞音乐的 fullScreen()+透明状态栏方案：
     *   · **绝不**调用 setDecorFitsSystemWindows(false)。真机取证：Qt 6.11 会在
     *     attach 后约 0.5s 重设窗口属性，把 decorFits 改回 true —— 窗口 frame 从
     *     [0,0] 掉到 [0,141]，整窗被推到状态栏之下，挖孔区域露出系统黑底
     *     （这正是「挖孔区域时黑时白」的根源）。
     *   · 改用传统 legacy flags（LAYOUT_FULLSCREEN|LAYOUT_STABLE）让内容布局到
     *     状态栏/导航条下方，Qt 不会碰这两个标志（福瑞音乐同款方案，同机型已验证）。
     *   · statusBarColor / decorView 背景按主题色补刷：即使窗口仍被系统 fit，
     *     状态栏那条区域也会被系统用 statusBarColor 画上主题底色，不会露黑。
     *
     * 必须在 Activity.super.onCreate() **之前**调用（cutoutMode 要赶在 Qt 读窗口
     * 尺寸之前生效）。
     */
    /**
     * 统一的 edge-to-edge 属性应用（prepare / setup / 守卫线程都走这里）：
     * legacy flags（LAYOUT_FULLSCREEN|LAYOUT_STABLE）+ SHORT_EDGES + 主题底色。
     * 幂等，重复调用无副作用。
     */
    /**
     * 调试开关：真机复现「非全面屏（窗口被系统 fit 到状态栏下面）」用。
     *
     * adb shell am start -n com.polyglot/com.polyglot.FuruiActivity --ez no_edge true
     *
     * 打开后不设置 LAYOUT_FULLSCREEN / shortEdges，系统会把窗口整体 fit 到
     * 状态栏与导航条之间——正是「挖孔非全面屏」机型上看到的形态。
     */
    public static volatile boolean sDebugNoEdge = false;

    private static void applyEdgeToEdge(Activity activity) {
        final Window window = activity.getWindow();
        if (window == null)
            return;
        // 退出视频全屏后必须先把系统栏显示出来：no_edge 分支下面会提前 return，
        // 放末尾会漏掉调试形态，状态栏/三键导航一直不回来。
        restoreBars(window);
        final View decor = window.getDecorView();
        if (sDebugNoEdge) {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                WindowManager.LayoutParams lp = window.getAttributes();
                lp.layoutInDisplayCutoutMode =
                        WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT;
                window.setAttributes(lp);
            }
            applyBarColors(window);
            window.setNavigationBarColor(sLastBg);
            return;
        }
        decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        window.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        window.clearFlags(WindowManager.LayoutParams.FLAG_TRANSLUCENT_STATUS
                | WindowManager.LayoutParams.FLAG_TRANSLUCENT_NAVIGATION);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }
        applyBarColors(window);
        window.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q)
            window.setNavigationBarContrastEnforced(false);
    }

    /** 退出视频全屏：把系统栏和非全屏的 decor 布局模式恢复回去。 */
    private static void restoreBars(Window window) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || window == null)
            return;
        // prepare() 在 super.onCreate() 之前跑，此时 decorView 还没 attach，
        // PhoneWindow.getInsetsController() 会对 null DecorView 调方法而 NPE。
        // 这一步只是"提前恢复"，真正在 setup()/退出全屏时会再刷一次，吞掉即可。
        try {
            window.setDecorFitsSystemWindows(true);
            WindowInsetsController controller = window.getInsetsController();
            if (controller == null)
                return;
            controller.show(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
            controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_BARS_BY_SWIPE);
        } catch (Throwable ignored) {
        }
    }

    /** 守卫线程按当前模式重刷：Qt 会在 attach / 旋转后把沉浸式属性改回去。 */
    private static void applyWindowMode(Activity activity) {
        if (sVideoFullscreen)
            applyVideoFullscreen(activity);
        else
            applyEdgeToEdge(activity);
    }

    /**
     * QML 进入/退出视频全屏时调用。真正隐藏系统栏并让 Qt 表面铺到屏幕原点，
     * 否则横屏挖孔机上窗口 frame 虽是全屏，android.R.id.content 仍被 ROM fit
     * 到 (cutoutLeft, statusBarHeight)，视频舞台就少了一圈、居中后左右黑边。
     */
    public static void setVideoFullscreen(Context context, final boolean on) {
        final Activity activity = resolveActivity(context);
        if (activity == null)
            return;
        Log.i("FuruiSystemUi", "setVideoFullscreen: " + on);
        sVideoFullscreen = on;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                applyWindowMode(activity);
                armGuard(activity);
            }
        });
    }

    private static void applyVideoFullscreen(Activity activity) {
        final Window window = activity.getWindow();
        if (window == null)
            return;
        final View decor = window.getDecorView();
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
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars()
                        | WindowInsets.Type.navigationBars());
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    /**
     * Qt 6.11 在 attach 后约 0.5~1s 会把 layoutInDisplayCutoutMode 重置回 never
     * （真机 dumpsys 取证：layoutInDisplayCutoutMode=never），系统因此把整个窗口
     * fit 到挖孔/状态栏之下，顶部露出黑条。setup() 在生命周期里的重刷不够及时
     * （focus 回调先于 Qt 的重置），所以这里放一个约 2s 的守卫：每 300ms 重申一次
     * edge-to-edge 属性，期间无论 Qt 何时重置都会被补回。
     */
    private static int sGuardRounds = 0;

    private static final Runnable sGuardTick = new Runnable() {
        @Override
        public void run() {
            final Activity activity = sActivity.get();
            if (activity == null || sGuardRounds <= 0)
                return;
            applyWindowMode(activity);
            sGuardRounds--;
            activity.getWindow().getDecorView().postDelayed(this, 300);
        }
    };

    private static void armGuard(Activity activity) {
        sGuardRounds = 7;
        activity.getWindow().getDecorView().removeCallbacks(sGuardTick);
        activity.getWindow().getDecorView().postDelayed(sGuardTick, 300);
    }

    public static void prepare(Activity activity) {
        if (activity == null || activity.getWindow() == null)
            return;
        // C++ 主题下发前的冷启动初值：按系统深浅色给底色（应用默认「跟随系统」，
        // 两者一致），避免启动瞬间挖孔区域闪黑或闪白。
        final int night = activity.getResources().getConfiguration().uiMode
                & android.content.res.Configuration.UI_MODE_NIGHT_MASK;
        sLastBg = night == android.content.res.Configuration.UI_MODE_NIGHT_YES
                ? 0xFF1B1D21 : 0xFFFFFFFF;
        sHasBg = true;
        Log.i("FuruiSystemUi", "prepare: night=" + night + " bg=0x" + Integer.toHexString(sLastBg));
        applyEdgeToEdge(activity);
    }

    public static void setup(Activity activity) {
        if (activity == null)
            return;
        sActivity = new WeakReference<>(activity);
        Window window = activity.getWindow();
        if (window == null)
            return;

        Log.i("FuruiSystemUi", "setup: hasBg=" + sHasBg + " bg=0x" + Integer.toHexString(sLastBg));
        applyEdgeToEdge(activity);

        installInsetsWatcher(activity);
        window.getDecorView().requestApplyInsets();
        armGuard(activity);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            Log.i("FuruiSystemUi", "setup: cutoutMode=" + window.getAttributes().layoutInDisplayCutoutMode
                    + " window=" + window.getDecorView().getWidth() + "x"
                    + window.getDecorView().getHeight());
        }
    }

    /**
     * 状态栏/导航栏图标明暗 + 挖孔区域底色：浅色主题用深色图标，深色主题用浅色图标。
     * 底色由 C++ 按当前 QML 报头颜色（Theme.surface）显式下发，Java 侧不再硬编码，
     * 保证挖孔区域与报头无缝、且随应用主题（默认跟随系统深浅色）实时切换。
     *
     * 由 C++ 从 Qt 渲染线程调用；Window/View 的 API 只能在 Android 主线程执行，
     * 否则触发 CalledFromWrongThreadException（真机日志可见），所以统一切到 UI 线程。
     */
    public static void setLightSystemBars(Context context, boolean light, int bgColor) {
        final Activity activity = resolveActivity(context);
        Log.i("FuruiSystemUi", "setLightSystemBars: light=" + light + " bg=0x" + Integer.toHexString(bgColor)
                + " activity=" + (activity != null));
        if (activity == null)
            return;
        sLastBg = bgColor;
        sHasBg = true;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                applySystemBars(activity, light);
            }
        });
    }

    /**
     * 前台常亮：应用在前台（窗口有焦点）时保持屏幕常亮。
     *
     * FLAG_KEEP_SCREEN_ON 只在窗口可见期间生效、随 Activity 生命周期自动失效，
     * 比 WakeLock 安全（不需要权限，也不会在后台偷偷耗电）。切到后台或锁屏后
     * 系统照常休眠；回到前台由 QML 的 activeChanged 再打开。
     */
    public static void setKeepScreenOn(Context context, final boolean on) {
        final Activity activity = resolveActivity(context);
        if (activity == null)
            return;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Window window = activity.getWindow();
                if (window == null)
                    return;
                if (on)
                    window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                else
                    window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
    }

    private static void applySystemBars(Activity activity, boolean light) {
        Window window = activity.getWindow();
        if (window == null)
            return;

        // 状态栏那条区域要么被 QML 报头盖住（窗口铺满时），要么由系统用
        // statusBarColor 绘制（窗口被 fit 时）——两种情况下刷主题色都正确。
        Log.i("FuruiSystemUi", "applySystemBars: light=" + light + " bg=0x" + Integer.toHexString(sLastBg));
        applyBarColors(window);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            applyLightBars(window, light);
            // Qt 在窗口 attach / 页面切换时会重设系统栏外观，延后一帧再补一次
            // （图标明暗 + 挖孔区域底色一起补）。
            window.getDecorView().postDelayed(new Runnable() {
                @Override
                public void run() {
                    final Window w = activity.getWindow();
                    if (w == null)
                        return;
                    applyBarColors(w);
                    applyLightBars(w, light);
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

    /** 状态栏/窗口背景统一切换点：所有路径（prepare/setup/applySystemBars）都走这里。 */
    private static void applyBarColors(Window window) {
        if (window == null)
            return;
        window.setStatusBarColor(sLastBg);
        window.getDecorView().setBackgroundColor(sLastBg);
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
        // 此刻 Qt 还在 attach 窗口，getRootWindowInsets() 读到的是"未被消费"的
        // 值（挖孔被并进 top/left）；随后 global layout 会报稳定值 0。若立即
        // 上报就出现 top=40→0 的抖动。延后到窗口尺寸就绪、Qt 初始化完成再读。
        decor.postDelayed(new Runnable() {
            @Override
            public void run() {
                // 窗口还没 measure 就跳过；global layout 监听会在就绪后补报。
                if (decor.getWidth() == 0 || decor.getHeight() == 0)
                    return;
                reportInsets(activity, decor);
            }
        }, 200);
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
        sLastLeft = -1;
        sLastTop = -1;
        sLastRight = -1;
        sLastBottom = -1;
        decor.getViewTreeObserver().addOnGlobalLayoutListener(
                new ViewTreeObserver.OnGlobalLayoutListener() {
                    @Override
                    public void onGlobalLayout() {
                        reportInsets(activity, decor);
                    }
                });
        // 首帧之前 root insets 读到的是"未消费"值（挖孔并进 top/left），
        // 紧接着 global layout 会报稳定值，立即 post 就形成 40→0 抖动。
        // 延后到窗口就绪再补一次；JNI 尚未注册时上报失败也不会记为已上报。
        decor.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (decor.getWidth() == 0 || decor.getHeight() == 0)
                    return;
                reportInsets(activity, decor);
            }
        }, 200);
    }

    private static void reportInsets(Activity activity, View decor) {
        reportInsets(activity, decor, false);
    }

    /** 任一原本有值的边突然归零：可能是过渡态，需要复核。 */
    private static boolean isZeroRegression(int left, int top, int right, int bottom) {
        return (sLastLeft > 0 && left == 0)
                || (sLastTop > 0 && top == 0)
                || (sLastRight > 0 && right == 0)
                || (sLastBottom > 0 && bottom == 0);
    }

    /**
     * @param confirmed 是否已经过"归零复核"。旋转 / requestApplyInsets 的过渡期
     *                  会短暂读到 0，若立即上报会覆盖正确值，QML 侧就出现
     *                  left=40→0 的抖动（真机可见）。首次读到归零时延迟复核一次。
     */
    private static void reportInsets(final Activity activity, final View decor, boolean confirmed) {
        WindowInsets insets = decor.getRootWindowInsets();
        if (insets == null)
            return;

        int leftPx = 0, topPx = 0, rightPx = 0, bottomPx = 0;
        final int sdk = Build.VERSION.SDK_INT;
        if (sdk >= Build.VERSION_CODES.R) {
            // 顶部只取纯状态栏 Type.statusBars()(bit 0)，**不并 displayCutout**：
            // 挖孔/刘海机若把挖孔并进 top，竖屏顶部会多留一个挖孔高度（实测白边翻倍）。
            // 导航条（三键/手势）单独问 Type.navigationBars()(bit 1)，取 bottom。
            // 必须用 getInsetsIgnoringVisibility：软键盘弹出时（adjustResize）可见口径的
            // bottom 会变成 0，收起后也不再触发布局变化，底栏会被导航条压住。
            android.graphics.Insets bars = insets.getInsetsIgnoringVisibility(
                    WindowInsets.Type.statusBars());
            topPx = bars.top;
            android.graphics.Insets nav = insets.getInsetsIgnoringVisibility(
                    WindowInsets.Type.navigationBars());
            bottomPx = nav.bottom;
            // 横屏挖孔在左/右：竖屏时这两项为 0，正是「非挖孔/竖屏挖孔」需要的语义。
            android.view.DisplayCutout cutout = insets.getDisplayCutout();
            if (cutout != null) {
                leftPx = Math.max(leftPx, cutout.getSafeInsetLeft());
                rightPx = Math.max(rightPx, cutout.getSafeInsetRight());
            }
        } else {
            topPx = insets.getSystemWindowInsetTop();
            bottomPx = insets.getSystemWindowInsetBottom();
            if (sdk >= Build.VERSION_CODES.P) {
                android.view.DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout != null) {
                    // 旧接口把挖孔算进 top，这里剥离，与 API 30+ 口径保持一致。
                    int cutoutTop = cutout.getSafeInsetTop();
                    if (cutoutTop > 0 && cutoutTop < topPx)
                        topPx -= cutoutTop;
                    leftPx = Math.max(leftPx, cutout.getSafeInsetLeft());
                    rightPx = Math.max(rightPx, cutout.getSafeInsetRight());
                }
            }
        }

        float density = activity.getResources().getDisplayMetrics().density;
        if (density <= 0f)
            density = 1f;
        final int leftDp = Math.round(leftPx / density);
        final int topDp = Math.round(topPx / density);
        final int rightDp = Math.round(rightPx / density);
        final int bottomDp = Math.round(bottomPx / density);

        // 旋转 / requestApplyInsets 的过渡期，getRootWindowInsets() 会短暂读到
        // 全 0；若立即上报就覆盖掉正确的安全区，QML 出现 left=40→0 的抖动。
        // 归零时延迟 200ms 复核一次，确认稳定后才认账。
        if (!confirmed && isZeroRegression(leftDp, topDp, rightDp, bottomDp)) {
            if (!sZeroCheckPending) {
                sZeroCheckPending = true;
                decor.postDelayed(new Runnable() {
                    @Override
                    public void run() {
                        sZeroCheckPending = false;
                        reportInsets(activity, decor, true);
                    }
                }, 200);
            }
            return;
        }
        sZeroCheckPending = false;

        if (leftDp == sLastLeft && topDp == sLastTop
                && rightDp == sLastRight && bottomDp == sLastBottom)
            return;
        try {
            nativeInsets(leftDp, topDp, rightDp, bottomDp);
        } catch (Throwable ignored) {
            // C++ 尚未注册（冷启动早期）时不要把值记成"已上报"，
            // 否则注册完成后相同的数值会被去重逻辑挡掉，QML 永远收不到。
            return;
        }
        sLastLeft = leftDp;
        sLastTop = topDp;
        sLastRight = rightDp;
        sLastBottom = bottomDp;
    }
}
