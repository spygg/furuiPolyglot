package cn.furui.french;

import android.os.Bundle;

import org.qtproject.qt.android.bindings.QtActivity;

/**
 * 全面屏（edge-to-edge）设置：
 *   · 内容画到状态栏/刘海下面，状态栏与导航栏透明；
 *   · 状态栏/刘海、底部手势条高度回传给 QML，由 QML 给 header 与底部导航留白，
 *     所以这里不再用 decorFitsSystemWindows(true) 让系统整体下移内容；
 *   · 返回前台时（Qt 会重置 insets 相关 flag）重新应用一次。
 *
 * 软键盘：本应用只有顶部搜索框需要输入，输入法覆盖底部不影响输入，
 * 因此关闭 decorFits 不会造成"输入框被键盘挡住"。
 */
public class FuruiActivity extends QtActivity {
    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        SystemUi.setup(this);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            // Qt 在恢复前台时可能重设窗口 flag，这里补一次透明状态栏
            SystemUi.setup(this);
        }
    }
}
