package cn.furui.french;

import android.graphics.Color;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

import org.qtproject.qt.android.bindings.QtActivity;

/**
 * 全面屏设置（照 furuibili FuruiActivity 移植）：
 *   · decorFitsSystemWindows(true)：软键盘继续走 adjustResize，输入框不被键盘挡住；
 *   · SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|LAYOUT_STABLE：内容画到状态栏下面；
 *   · 清掉半透明系统栏 flag、加 DRAWS_SYSTEM_BAR_BACKGROUNDS、状态栏透明。
 */
public class FuruiActivity extends QtActivity {
    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        applyEdgeToEdge();
    }

    private void applyEdgeToEdge() {
        Window window = getWindow();
        if (window == null)
            return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(true);
        }
        View decor = window.getDecorView();
        decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        window.clearFlags(WindowManager.LayoutParams.FLAG_TRANSLUCENT_STATUS
                | WindowManager.LayoutParams.FLAG_TRANSLUCENT_NAVIGATION);
        window.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        window.setStatusBarColor(Color.TRANSPARENT);
    }
}
