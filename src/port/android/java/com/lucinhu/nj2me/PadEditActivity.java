package com.lucinhu.nj2me;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

import java.util.List;

/**
 * The one screen where a game is set up: where the picture goes and where the
 * keys go, together.
 *
 * <p>They belong on one screen because they are one decision.  A 240x320 game
 * on a tall phone leaves black bands above and below the picture, the player
 * wants the controls in those bands rather than on top of the game, and the
 * only way to judge that is to see both at once - which is why the stage here
 * is the whole window, the picture is drawn at exactly the size and position
 * {@link PictureFit} says the port will paint it, and the keypad floats over it
 * in the coordinates it will have in the game.
 *
 * <p>Dragging empty space moves the picture, pinching empty space scales it;
 * dragging a key moves that key, and a long press still adds one.  Saving
 * writes the keys to the shared pad blob and the picture to this game's
 * sidecar, so the game picks both up when it resumes.
 */
public class PadEditActivity extends Activity implements PadView.EditListener, PadView.Sink {

    private PadConfig work;
    private PadView pad;
    private PictureFrame frame;
    private int screenW = JarStore.DEF_W;
    private int screenH = JarStore.DEF_H;

    /* The game being set up, or null when the editor was opened on its own
     * (the library's ⋮ menu) to edit the shared keys and picture. */
    private JarStore.Entry entry;
    private String jarName;

    private int viewMode = PictureFit.MODE_INT;
    private float viewZoom = 1f;
    private float viewPanX, viewPanY;
    private boolean pictureEdited;
    private boolean resetSharedPicture;
    private int detW, detH;
    /** Published by the frame on every draw, so a drag can be clamped. */
    private float maxPanX, maxPanY;

    private View toolbar;
    private TextView barPill;
    /* The dialog whose rows are live right now, so a row can close it. */
    private AlertDialog openBox;

    /**
     * The window as the game will paint it.
     *
     * <p>Black where the port would leave black, the MIDlet's rectangle where
     * the chosen fit puts it.  Deliberately not a mock-up: the numbers come
     * from the same arithmetic the presenter uses, so a key the player parks
     * in a bar is in that bar in the game too.
     */
    private class PictureFrame extends View {
        PictureFrame(android.content.Context c) {
            super(c);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            Paint p = new Paint();
            p.setColor(Color.BLACK);
            canvas.drawRect(0, 0, w, h, p);
            if (w <= 0 || h <= 0) {
                return;
            }
            PictureFit fit = PictureFit.of(w, h, screenW, screenH, viewMode,
                    viewZoom, viewPanX, viewPanY, detW, detH);
            maxPanX = PictureFit.maxPan(w, fit.w);
            maxPanY = PictureFit.maxPan(h, fit.h);

            float l = fit.x, t = fit.y, r = fit.x + fit.w, b = fit.y + fit.h;
            p.setColor(Color.argb(255, 48, 96, 48));
            canvas.drawRect(l, t, r, b, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(2f);
            p.setColor(Color.argb(255, 235, 235, 235));
            canvas.drawRect(l, t, r, b, p);
            p.setStyle(Paint.Style.FILL);

            p.setColor(Color.WHITE);
            p.setTextAlign(Paint.Align.CENTER);
            p.setTextSize(Math.max(16f, Math.min(w, h) * 0.030f));
            canvas.drawText(screenW + "x" + screenH + Loc.t(" 游戏画面"), w / 2f,
                    t + fit.h / 2f, p);
            p.setTextSize(Math.max(12f, Math.min(w, h) * 0.023f));
            p.setColor(Color.argb(230, 255, 220, 120));
            canvas.drawText(viewText(), w / 2f,
                    t + fit.h / 2f + p.getTextSize() * 1.8f, p);
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Md3.init(this);
        jarName = getIntent().getStringExtra("jar");
        screenW = getIntent().getIntExtra("w", JarStore.DEF_W);
        screenH = getIntent().getIntExtra("h", JarStore.DEF_H);
        if (jarName != null) {
            entry = JarStore.byName(this, jarName);
        }
        if (entry != null) {
            screenW = entry.w;
            screenH = entry.h;
            viewMode = entry.viewMode;
            viewZoom = entry.zoom > 0.05f ? entry.zoom : 1f;
            viewPanX = entry.panX;
            viewPanY = entry.panY;
            detW = entry.detW;
            detH = entry.detH;
            setRequestedOrientation(entry.orientation.requestFor(screenW, screenH));
        }
        if (entry == null || !entry.viewSet) {
            PadConfig.Picture shared = PadConfig.Picture.load(this);
            if (shared != null) {
                viewMode = shared.mode;
                viewZoom = shared.zoom;
                viewPanX = shared.panX;
                viewPanY = shared.panY;
            }
        }
        work = PadConfig.forGame(this, jarName).copy();
        Ui.edgeToEdge(getWindow());
        Ui.apply(this, Ui.immersive(this));

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Md3.surface);

        frame = new PictureFrame(this);
        root.addView(frame, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        pad = new PadView(this, work);
        pad.setEditing(true);
        pad.setEditListener(this);
        pad.setSink(this);
        root.addView(pad, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        /* The bars float over the stage instead of shrinking it: the stage has
         * to be the window the game gets, or the preview would be a lie.  They
         * only take the touches that land on a button - the rest falls through
         * to the keypad underneath, so a key under the toolbar is still
         * draggable. */
        toolbar = buildToolbar();
        FrameLayout.LayoutParams tlp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tlp.gravity = Gravity.TOP;
        root.addView(toolbar, tlp);

        /* What the toolbar leaves behind when it is put away: a key the player
         * wants at the very top of the screen would otherwise sit under it. */
        barPill = new TextView(this);
        barPill.setText(Loc.t("▾ 工具条"));
        Md3.overlayHandle(barPill, this);
        Md3.type(barPill, 12f, Md3.OVERLAY_TEXT, false);
        barPill.setPadding(dp(12), dp(6), dp(12), dp(6));
        barPill.setVisibility(View.GONE);
        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        plp.gravity = Gravity.TOP | Gravity.CENTER_HORIZONTAL;
        plp.topMargin = dp(6);
        root.addView(barPill, plp);
        barPill.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setToolbarVisible(true);
            }
        });

        setContentView(root);
        /* The editor has to show the same safe area the game will use. */
        final boolean immersive = Ui.immersive(this);
        root.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets in) {
                int[] e = Ui.insets(in, immersive);
                pad.setSafeAreaPx(e[0], e[1], e[2], e[3]);
                toolbar.setPadding(dp(6) + e[0], dp(4) + e[1], dp(6) + e[2], dp(4));
                barPill.setPadding(dp(12) + e[0], dp(6), dp(12) + e[2], dp(6));
                return in;
            }
        });
        root.requestApplyInsets();
        showTip();
    }

    /**
     * The gestures, told once, instead of a strip of small print along the
     * bottom that was in the way of the keys the player was placing.
     */
    /**
     * The gestures, told once, instead of a strip of small print along the
     * bottom that was in the way of the keys the player was placing.
     */
    private void showTip() {
        if (getSharedPreferences("pad", MODE_PRIVATE).getBoolean("tipOff", false)) {
            return;
        }
        LinearLayout box = Md3.body(this);
        box.addView(Md3.title(this, Loc.t("调整画面和按键")));
        box.addView(Md3.supporting(this, Loc.t("这一页同时管两件事：游戏画面放在哪，按键摆在哪。")),
                Md3.gap(this, 6));
        box.addView(Md3.section(this, Loc.t("画面"), Loc.t("拖动空白处移动 · 双指缩放")), Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("按键"), Loc.t("长按空白添加 · 拖动摆位置 · 双指按按键改大小")),
                Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("长按按键"), Loc.t("改键 / 复制 / 删除")), Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("滑杆"), Loc.t("按键在游戏里的透明度")), Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("淡黄框"), Loc.t("避开刘海 / 挖孔的可用区")), Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("工具条"), Loc.t("点 ▴ 收起来，点顶部「▾ 工具条」再打开")),
                Md3.gap(this, 16));
        box.addView(Md3.section(this, Loc.t("≡ 菜单按钮"), Loc.t("拖到顺手的地方；压在工具条下面时先点 ▴ 收起工具条")),
                Md3.gap(this, 16));

        final CheckBox never = new CheckBox(this);
        never.setText(Loc.t("不再提示"));
        never.setTextColor(Md3.onSurface);
        never.setButtonTintList(android.content.res.ColorStateList.valueOf(Md3.primary));
        box.addView(never, Md3.gap(this, 16));

        Md3.show(new AlertDialog.Builder(this)
                .setView(Md3.scroller(this, box))
                .setPositiveButton(Loc.t("知道了"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        if (never.isChecked()) {
                            getSharedPreferences("pad", MODE_PRIVATE).edit()
                                    .putBoolean("tipOff", true).apply();
                        }
                    }
                }), this);
    }


    /** Puts the toolbar away so the top of the screen can hold a key. */
    /** The transparency slider's readout, in the editor and nowhere else. */
    private String pctText() {
        return Math.round(work.opacity * 100f) + "%";
    }

    private void setToolbarVisible(boolean visible) {
        if (toolbar != null) {
            toolbar.setVisibility(visible ? View.VISIBLE : View.GONE);
        }
        if (barPill != null) {
            barPill.setVisibility(visible ? View.GONE : View.VISIBLE);
        }
    }

    @Override
    public void onBackPressed() {
        confirmDiscard();
    }

    /* ------------------------------------------------------------- the bar */

    private View buildToolbar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setBackgroundColor(Md3.surfaceContainer);
        bar.setPadding(dp(6), dp(4), dp(6), dp(4));

        bar.addView(button(Loc.t("布局"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                layoutDialog();
            }
        }));
        bar.addView(button(Loc.t("画面"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                viewDialog();
            }
        }));
        bar.addView(button(Loc.t("重置"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                work.replaceWith(PadConfig.defaults(pad.getWidth(), pad.getHeight()));
                if (entry == null) {
                    viewMode = PictureFit.MODE_INT;
                    viewZoom = 1f;
                    viewPanX = viewPanY = 0f;
                    resetSharedPicture = true;
                    pictureEdited = false;
                    frame.invalidate();
                }
                refresh();
            }
        }));
        bar.addView(button(Loc.t("保存"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                save();
            }
        }));
        bar.addView(button(menuLabel(), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                /* Hide or show the ≡ handle.  It is placed by dragging it on
                 * the pad, so this is only the switch; the position stays. */
                work.menuVisible = !work.menuVisible;
                ((TextView) v).setText(menuLabel());
                pad.setConfig(work);
                pad.invalidate();
            }
        }));
        bar.addView(button(Loc.t("取消"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                confirmDiscard();
            }
        }));

        SeekBar slider = new SeekBar(this);
        /* the platform slider is teal in the dark theme and would disappear on
         * a light palette; both halves wear the accent instead */
        slider.getProgressDrawable().setColorFilter(Md3.primary,
                android.graphics.PorterDuff.Mode.SRC_IN);
        slider.getThumb().setColorFilter(Md3.primary,
                android.graphics.PorterDuff.Mode.SRC_IN);
        slider.setMax(85);
        slider.setProgress(Math.round(work.opacity * 100f) - 5);
        final TextView pct = new TextView(this);
        Md3.type(pct, 12f, Md3.onSurfaceVariant, false);
        pct.setGravity(Gravity.CENTER);
        pct.setText(pctText());
        pct.setPadding(dp(8), 0, 0, 0);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                work.opacity = (progress + 5) / 100f;
                pct.setText(pctText());
                pad.setConfig(work);
            }

            @Override
            public void onStartTrackingTouch(SeekBar sb) {
                /* The editor paints the caps solid so they can be placed, so a
                 * slider moved without this appears to do nothing at all. */
                pad.setPreviewOpacity(true);
            }

            @Override
            public void onStopTrackingTouch(SeekBar sb) {
                pad.setPreviewOpacity(false);
            }
        });
        LinearLayout.LayoutParams slp = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        slp.setMargins(dp(8), 0, 0, 0);
        bar.addView(slider, slp);
        bar.addView(pct);

        /* The strip can get out of the way: a player who wants a key along the
         * very top of the screen should not have to place it under the tools
         * they are using to place it. */
        bar.addView(button("\u25b4", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setToolbarVisible(false);
            }
        }));
        return bar;
    }

    /** "≡开" while the handle is shown, "≡关" while it is hidden. */
    private String menuLabel() {
        return work.menuVisible ? Loc.t("\u2261\u5f00") : Loc.t("\u2261\u5173");
    }

    private TextView button(String label, View.OnClickListener click) {
        TextView t = new TextView(this);
        t.setText(label);
        /* five call-to-action labels and a slider share one row, so this is the
         * compact Material 3 text button rather than the full-size one */
        Md3.compactButton(t, this);
        t.setOnClickListener(click);
        return t;
    }

    /**
     * Redraw, and stop claiming the layout is still the preset it started as:
     * every caller of this is a change the player made by hand (the preset
     * picker redraws through pad.invalidate() instead).
     */
    private void refresh() {
        work.preset = PadConfig.PRESET_CUSTOM;
        pad.setConfig(work);
        pad.requestLayout();
        pad.invalidate();
    }

    /* -------------------------------------------------------- the picture */

    @Override
    public void onViewGesture(float zoomFactor, float dx, float dy) {
        pictureEdited = true;
        viewZoom *= zoomFactor;
        if (viewZoom < 0.25f) {
            viewZoom = 0.25f;
        } else if (viewZoom > 8f) {
            viewZoom = 8f;
        }
        viewPanX += dx;
        viewPanY += dy;
        clampPan();
        frame.invalidate();
    }

    private void clampPan() {
        viewPanX = PictureFit.clampPan(viewPanX, maxPanX);
        viewPanY = PictureFit.clampPan(viewPanY, maxPanY);
    }

    private String viewText() {
        return viewName(viewMode) + " " + zoomText() + Loc.t(" · 偏移 ") + panText()
                + Loc.t(" · 可挪 ") + Math.round(maxPanX) + "/" + Math.round(maxPanY);
    }

    private String panText() {
        return Math.round(viewPanX) + "," + Math.round(viewPanY);
    }

    private String zoomText() {
        return (Math.round(viewZoom * 100f) / 100f) + "x";
    }

    private static String viewName(int mode) {
        if (mode == PictureFit.MODE_FILL) {
            return Loc.t("铺满屏幕");
        }
        if (mode == PictureFit.MODE_AUTO) {
            return Loc.t("适配画面");
        }
        return Loc.t("整数倍缩放");
    }

    /**
     * How the picture is fitted, and the two ways to place it.
     *
     * <p>Picking a fit keeps the player's zoom and offset, because that is what
     * the port does: the fit decides the base scale, it does not take the
     * picture away from the finger that moved it.
     */
    /**
     * How the picture is fitted, and the two ways to place it.
     *
     * <p>Picking a fit keeps the player's zoom and offset, because that is what
     * the port does: the fit decides the base scale, it does not take the
     * picture away from the finger that moved it.
     */
    private void viewDialog() {
        final int[] modes = { PictureFit.MODE_INT, PictureFit.MODE_FILL, PictureFit.MODE_AUTO };
        final int shown = viewMode == PictureFit.MODE_CUSTOM ? PictureFit.MODE_INT : viewMode;
        final boolean adopt = detW > 0;
        int n = modes.length + (adopt ? 3 : 2);
        String[] labels = new String[n];
        String[] hints = new String[n];
        labels[0] = Loc.t("整数倍缩放");
        hints[0] = Loc.t("默认，像素最清晰，边上留黑边");
        labels[1] = Loc.t("铺满屏幕");
        hints[1] = Loc.t("放到最大，不裁画面");
        labels[2] = Loc.t("适配画面");
        hints[2] = Loc.t("只画 MIDlet 真正画到的那块");
        labels[3] = Loc.t("微调位置");
        hints[3] = Loc.t("用方向按钮一点点挪");
        labels[4] = Loc.t("居中");
        hints[4] = Loc.t("偏移归零，缩放回到 1.0");
        if (adopt) {
            labels[5] = Loc.t("用 ") + detW + "x" + detH + Loc.t(" 作为分辨率");
            hints[5] = Loc.t("端口测到的画布大小，下次启动生效");
        }
        int checked = shown == modes[1] ? 1 : (shown == modes[2] ? 2 : 0);
        Md3.chooser(this, Md3.IC_SCREEN, Loc.t("游戏画面"),
                Loc.t("当前：") + viewName(shown) + " " + zoomText() + Loc.t(" · 偏移 ") + panText()
                        + Loc.t(" · 可挪 ±") + Math.round(maxPanX) + "/±" + Math.round(maxPanY),
                labels, hints, checked, new Md3.Choice() {
                    @Override
                    public void picked(int which, AlertDialog d) {
                        if (which < modes.length) {
                            pictureEdited = true;
                            viewMode = modes[which];
                        } else if (which == 3) {
                            nudgeDialog();
                            return;
                        } else if (which == 4) {
                            pictureEdited = true;
                            viewZoom = 1f;
                            viewPanX = 0f;
                            viewPanY = 0f;
                        } else {
                            adoptDetected();
                        }
                        frame.invalidate();
                    }
                });
    }


    /** Arrow buttons, for placing the picture when a drag is too coarse. */
    /** Arrow buttons, for placing the picture when a drag is too coarse. */
    private void nudgeDialog() {
        final int step = Math.max(4,
                Math.round(Math.min(pad.getWidth(), pad.getHeight()) * 0.02f));
        LinearLayout box = Md3.body(this);
        box.addView(Md3.title(this, Loc.t("微调位置")));
        final TextView info = Md3.supporting(this, "");
        box.addView(info, Md3.gap(this, 6));

        LinearLayout grid = new LinearLayout(this);
        grid.setOrientation(LinearLayout.VERTICAL);
        grid.addView(nudgeRow(new String[] { null, "\u2191", null }, step, info));
        grid.addView(nudgeRow(new String[] { "\u2190", Loc.t("居中"), "\u2192" }, step, info));
        grid.addView(nudgeRow(new String[] { null, "\u2193", null }, step, info));
        box.addView(grid, Md3.gap(this, 12));
        updateNudge(info, step);

        Md3.show(new AlertDialog.Builder(this)
            .setView(Md3.scroller(this, box))
            .setNegativeButton(Loc.t("关闭"), null), this);
    }


    /**
     * One row of the nudge cross: an arrow, 居中, or the gap where the cross
     * has no arm.  The arrow's direction is its own label, so one builder can
     * make all five buttons.
     */
    private View nudgeRow(String[] cells, final int step, final TextView info) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER);
        for (int i = 0; i < 3; i++) {
            final String label = cells[i];
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(52), 1f);
            lp.setMargins(dp(2), dp(2), dp(2), dp(2));
            if (label == null) {
                row.addView(new View(this), lp);
                continue;
            }
            final boolean centre = Loc.t("居中").equals(label);
            final float ax = "\u2190".equals(label) ? -step : ("\u2192".equals(label) ? step : 0f);
            final float ay = "\u2191".equals(label) ? -step : ("\u2193".equals(label) ? step : 0f);
            TextView t = new TextView(this);
            t.setText(label);
            t.setGravity(Gravity.CENTER);
            Md3.tonalButton(t, this);
            t.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    pictureEdited = true;
                    if (centre) {
                        viewZoom = 1f;
                        viewPanX = 0f;
                        viewPanY = 0f;
                    } else {
                        viewPanX += ax;
                        viewPanY += ay;
                    }
                    clampPan();
                    frame.invalidate();
                    updateNudge(info, step);
                }
            });
            row.addView(t, lp);
        }
        return row;
    }

    private void updateNudge(TextView info, int step) {
        info.setText(Loc.t("每步 ") + step + Loc.t(" px · 可挪 ±") + Math.round(maxPanX)
                + " / ±" + Math.round(maxPanY) + Loc.t(" px\n当前偏移 ") + panText()
                + " · " + viewName(viewMode) + " " + zoomText());
    }

    /** Take the port's measurement as this game's canvas size, next launch. */
    private void adoptDetected() {
        if (entry == null) {
            return;
        }
        entry.w = detW;
        entry.h = detH;
        JarStore.write(this, entry);
        screenW = detW;
        screenH = detH;
        toast(Loc.t("已改成 ") + detW + "x" + detH + Loc.t("，下次启动生效"));
    }

    private void saveDefault() {
        work.save(this);
        // An automatic fit is specific to this canvas. Only share a position
        // that the player actually picked, leaving other games free to auto-fit.
        if (pictureEdited || (entry != null && entry.viewSet)) {
            new PadConfig.Picture(viewMode, viewZoom, viewPanX, viewPanY).save(this);
        } else if (resetSharedPicture) {
            PadConfig.Picture.clear(this);
        }
        resetSharedPicture = false;
        pictureEdited = false;
        if (entry != null) {
            // This action takes effect even if the player leaves via Back.
            PadConfig.forgetGame(this, jarName);
            entry.viewSet = false;
            JarStore.write(this, entry);
        }
    }

    private void save() {
        if (entry == null) {
            saveDefault();
            toast(Loc.t("已保存默认布局"));
        } else {
            PadConfig.saveForGame(this, jarName, work, pad.getWidth(), pad.getHeight());
            if (pictureEdited) {
                entry.viewMode = viewMode;
                entry.zoom = viewZoom;
                entry.panX = viewPanX;
                entry.panY = viewPanY;
                entry.viewSet = true;
            }
            JarStore.write(this, entry);
            toast(Loc.t("已保存本游戏布局"));
        }
        finish();
    }

    private void followDefault() {
        PadConfig.forgetGame(this, jarName);
        entry.viewSet = false;
        JarStore.write(this, entry);
        toast(Loc.t("本游戏已跟随默认布局"));
        finish();
    }

    /* ------------------------------------------------------------- dialogs */

    /** Shows a body built with the Md3 anatomy; its rows act through rowAction. */
    private AlertDialog showBox(LinearLayout box, String negative) {
        openBox = Md3.show(new AlertDialog.Builder(this)
                .setView(Md3.scroller(this, box))
                .setNegativeButton(negative, null), this);
        return openBox;
    }

    /** A 56dp dialog row that closes the open dialog and then does its work. */
    private LinearLayout rowAction(int icon, String label, String hint, final Runnable action) {
        return Md3.row(this, icon, label, hint, false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (openBox != null) {
                    openBox.dismiss();
                }
                action.run();
            }
        });
    }

    /* ----------------------------------------------------- pad edit callbacks */

    @Override
    public void onKeyLongPress(final PadConfig.Key key) {
        LinearLayout box = Md3.body(this);
        box.addView(Md3.title(this, KeyCatalog.labelOf(key.code)));
        box.addView(Md3.supporting(this, Loc.t("这个按键要做什么")), Md3.gap(this, 6));
        box.addView(rowAction(Md3.IC_KEYS, Loc.t("改键"), Loc.t("换成别的 MIDP 按键"), new Runnable() {
            @Override
            public void run() {
                pickKey(key, 0, 0);
            }
        }), Md3.gap(this, 12));
        box.addView(rowAction(Md3.IC_KEYS, key.code2 != 0 ? Loc.t("改组合键") : Loc.t("加组合键"),
                key.code2 != 0
                        ? Loc.t("现在是 ") + KeyCatalog.labelOf(key.code) + " + "
                          + KeyCatalog.labelOf(key.code2)
                        : Loc.t("再选一个键，两颗一起按下"),
                new Runnable() {
            @Override
            public void run() {
                pickCombo(key);
            }
        }), Md3.gap(this, 12));
        box.addView(rowAction(Md3.IC_RENAME, Loc.t("复制一个"), Loc.t("在旁边再放一个同样的键"), new Runnable() {
            @Override
            public void run() {
                work.keys.add(new PadConfig.Key(key.code,
                        clamp01(key.x + 0.04f), clamp01(key.y + 0.04f),
                        key.w, key.h));
                refresh();
            }
        }));
        box.addView(Md3.divider(this));
        box.addView(Md3.dangerRow(this, Md3.IC_DELETE, Loc.t("删除这个键"), new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (openBox != null) {
                    openBox.dismiss();
                }
                work.keys.remove(key);
                refresh();
            }
        }));
        showBox(box, Loc.t("关闭"));
    }


    @Override
    public void onEmptyLongPress(float nx, float ny) {
        pickKey(null, nx, ny);
    }

    /**
     * Swap in one of the built-in layouts.
     *
     * <p>This replaces every key rather than merging: the point of "数字键盘" is
     * that a game using digits gets twelve keys where a D-pad was, and keeping
     * both would leave the old layout sitting under the new one.
     */
    /**
     * Swap in one of the built-in layouts.
     *
     * <p>This replaces every key rather than merging: the point of a preset is
     * that a game gets the whole pad it needs, and keeping the old keys would
     * leave them sitting under the new ones.
     */
    private void layoutDialog() {
        final int[] ids = PadConfig.PRESET_IDS;
        final List<String> mine = PadConfig.layoutNames(this);
        final int n = ids.length;
        final int saveIdx = n + mine.size();
        final int defIdx = saveIdx + 1;
        final int followIdx = defIdx + 1;
        String[] labels = new String[followIdx + (entry == null ? 0 : 1)];
        String[] hints = new String[labels.length];
        int checked = -1;
        for (int i = 0; i < n; i++) {
            labels[i] = PadConfig.presetName(ids[i]);
            hints[i] = PadConfig.presetHint(ids[i]);
            if (ids[i] == work.preset) {
                checked = i;
            }
        }
        for (int i = 0; i < mine.size(); i++) {
            labels[n + i] = Loc.t("我的布局：") + mine.get(i);
            hints[n + i] = Loc.t("自己存下来的这一套");
        }
        labels[saveIdx] = Loc.t("保存当前为…");
        hints[saveIdx] = Loc.t("起个名字，以后还能挑出来用");
        labels[defIdx] = Loc.t("设为默认布局");
        hints[defIdx] = Loc.t("没有单独设置的游戏都使用这套按键和画面");
        if (entry != null) {
            labels[followIdx] = Loc.t("跟随默认布局");
            hints[followIdx] = Loc.t("清除本游戏的按键和画面调整，返回游戏");
        }

        Md3.chooser(this, Md3.IC_KEYS, Loc.t("悬浮按键布局"),
                Loc.t("整套换掉现在的按键（当前：") + PadConfig.presetName(work.preset) + Loc.t("）"),
                labels, hints, checked, new Md3.Choice() {
                    @Override
                    public void picked(int which, AlertDialog d) {
                        if (which < n) {
                            /* Built for the window the game will get, not for a
                             * guess: the presets are written in short-side
                             * units, so a landscape window must be told to the
                             * factory or the keys land in the wrong place. */
                            int vw = pad.getWidth() > 0 ? pad.getWidth() : screenW;
                            int vh = pad.getHeight() > 0 ? pad.getHeight() : screenH;
                            work.applyPreset(PadConfig.byId(ids[which], vw, vh));
                            pad.setConfig(work);
                            pad.invalidate();
                        } else if (which < saveIdx) {
                            String name = mine.get(which - n);
                            PadConfig p = PadConfig.loadLayout(PadEditActivity.this, name);
                            if (p != null) {
                                work.applyPreset(p);
                                pad.setConfig(work);
                                pad.invalidate();
                                toast(Loc.t("已用上「") + name + Loc.t("」"));
                            }
                        } else if (which == saveIdx) {
                            nameLayout();
                        } else if (which == defIdx) {
                            saveDefault();
                            toast(Loc.t("已更新默认布局"));
                        } else {
                            followDefault();
                        }
                    }
                });
    }

    /** Ask for a name and keep the current arrangement under it. */
    private void nameLayout() {
        final EditText input = new EditText(this);
        input.setHint(Loc.t("比如「街机」「右手」"));
        Md3.field(input, this);
        LinearLayout box = Md3.body(this);
        box.addView(Md3.title(this, Loc.t("保存这套按键")));
        box.addView(Md3.supporting(this, Loc.t("存下来以后可以从「悬浮按键布局」里再挑出来")),
                Md3.gap(this, 8));
        box.addView(input);
        Md3.show(new AlertDialog.Builder(this)
                .setView(Md3.scroller(this, box))
                .setPositiveButton(Loc.t("保存"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        String name = input.getText().toString().trim();
                        if (name.length() == 0) {
                            toast(Loc.t("没写名字，没保存"));
                            return;
                        }
                        PadConfig.saveLayout(PadEditActivity.this, name, work);
                        toast(Loc.t("已保存「") + name + Loc.t("」"));
                    }
                })
                .setNegativeButton(Loc.t("取消"), null), this);
    }

    /** A keycap's width for `u` short-side units - square on any window. */
    private float unitW(float u) {
        int w = pad.getWidth();
        int h = pad.getHeight();
        int m = Math.min(w, h);
        return (w > 0 && h > 0) ? (u * m / w) : u;
    }

    private float unitH(float u) {
        int w = pad.getWidth();
        int h = pad.getHeight();
        int m = Math.min(w, h);
        return (w > 0 && h > 0) ? (u * m / h) : u;
    }

    /** Add a key here, or re-point an existing one. */
    /**
     * Pick the second code of a combo cap.
     *
     * <p>A combo is what a diagonal on a feature phone really is: the game
     * reads Canvas.getKeyStates() and sees "left and up", which is a walk, not
     * a stray digit.  The same key again clears the combo.
     */
    private void pickCombo(final PadConfig.Key key) {
        final List<KeyCatalog.Item> items = KeyCatalog.items();
        String[] labels = new String[items.size() + 1];
        labels[0] = Loc.t("不要组合键");
        for (int i = 0; i < items.size(); i++) {
            labels[i + 1] = items.get(i).label + Loc.t("　(") + items.get(i).code + ")";
        }
        Md3.show(new AlertDialog.Builder(this)
            .setCustomTitle(Md3.headline(this,
                    Loc.t("和「") + KeyCatalog.labelOf(key.code) + Loc.t("」一起按的键"),
                    Loc.t("两颗键同一下同一起，MIDlet 会同时看到它们")))
            .setItems(labels, new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface d, int which) {
                    if (which == 0) {
                        key.code2 = 0;
                    } else {
                        int code = items.get(which - 1).code;
                        key.code2 = (code == key.code) ? 0 : code;
                    }
                    refresh();
                }
            }), this, true);
    }

    /** Add a key here, or re-point an existing one. */
    private void pickKey(final PadConfig.Key existing, final float nx, final float ny) {
        final List<KeyCatalog.Item> items = KeyCatalog.items();
        String[] labels = new String[items.size()];
        for (int i = 0; i < items.size(); i++) {
            labels[i] = items.get(i).label + Loc.t("　(") + items.get(i).code + ")";
        }
        Md3.show(new AlertDialog.Builder(this)
            .setCustomTitle(Md3.headline(this,
                    existing == null ? Loc.t("添加按键") : Loc.t("改成哪个键"),
                    Loc.t("括号里是 MIDlet 收到的按键编号")))
            .setItems(labels, new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface d, int which) {
                    int code = items.get(which).code;
                    if (existing != null) {
                        existing.code = code;
                    } else {
                        work.keys.add(new PadConfig.Key(code, clamp01(nx), clamp01(ny),
                                unitW(0.15f), unitH(0.15f)));
                    }
                    refresh();
                }
            }), this, true);
    }


    private static float clamp01(float v) {
        return v < 0f ? 0f : (v > 0.9f ? 0.9f : v);
    }

    private void confirmDiscard() {
        LinearLayout box = Md3.body(this);
        box.addView(Md3.title(this, Loc.t("放弃这次修改？")));
        box.addView(Md3.supporting(this, Loc.t("这一页的按键和画面位置都还没保存。")), Md3.gap(this, 6));
        AlertDialog d = Md3.show(new AlertDialog.Builder(this)
            .setPositiveButton(Loc.t("放弃"), new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface d, int w) {
                    finish();
                }
            })
            .setNegativeButton(Loc.t("继续编辑"), null)
            .setView(Md3.scroller(this, box)), this);
        Md3.errorButton(d, DialogInterface.BUTTON_POSITIVE);
    }


    /* ------------------------------------------- the sink the pad talks to */

    /*
     * The editor is not playing anything: the pad is in edit mode, where a
     * touch moves a key instead of pressing one, so the two press callbacks
     * cannot fire.  Only the picture gesture has something to do here.
     */

    @Override
    public void onPadKey(int androidKeyCode, boolean down) {
    }

    @Override
    public void onGameTouch(int pointerId, int phase, float x, float y) {
    }

    private void toast(String s) {
        android.widget.Toast.makeText(this, s, android.widget.Toast.LENGTH_SHORT).show();
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
