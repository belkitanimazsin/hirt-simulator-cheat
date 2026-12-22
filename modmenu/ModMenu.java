package com.nyx.modmenu;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

public class ModMenu {
    public static native void setCheat(int id, boolean enabled);
    public static native void doAction(int id);
    public static native void setAirbrakeSpeed(float speed);
    public static native void setTpDistance(float dist);
    public static native void setFov(float fovDeg);

    private static final int COL_BG        = Color.parseColor("#F0101118");
    private static final int COL_CARD      = Color.parseColor("#FF191B26");
    private static final int COL_ACCENT    = Color.parseColor("#FFE04F5F");
    private static final int COL_ACCENT_LT = Color.parseColor("#FFFF7A88");
    private static final int COL_BORDER    = Color.parseColor("#55E04F5F");
    private static final int COL_TAB_OFF   = Color.parseColor("#FF1E202D");
    private static final int COL_MUTED     = Color.parseColor("#FF8E92A4");

    private static class FovView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float fovDeg = 30f;

        FovView(Context ctx) {
            super(ctx);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(3f);
            paint.setColor(Color.parseColor("#88FF7A88"));
        }

        void setFovDeg(float deg) {
            fovDeg = deg;
            invalidate();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float cx = getWidth() / 2f;
            float cy = getHeight() / 2f;
            float minDim = Math.min(getWidth(), getHeight());
            float radius = (fovDeg / 90f) * (minDim * 0.48f);
            canvas.drawCircle(cx, cy, radius, paint);
        }
    }

    private static int dp(Activity act, float v) {
        return (int) TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, act.getResources().getDisplayMetrics());
    }

    private static GradientDrawable rounded(int color, int radiusDp, int strokeColor, int strokeDp, Activity act) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dp(act, radiusDp));
        if (strokeDp > 0) {
            d.setStroke(dp(act, strokeDp), strokeColor);
        }
        return d;
    }

    public static void init(final Activity act) {
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                buildUi(act);
            }
        });
    }

    private static Button makeActionBtn(Activity act, String text, final int actionId, final LinearLayout panelToHide) {
        Button b = new Button(act);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextColor(Color.WHITE);
        b.setTextSize(12);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setPadding(dp(act, 10), dp(act, 8), dp(act, 10), dp(act, 8));
        b.setMinimumHeight(0);
        b.setMinHeight(0);
        b.setBackground(rounded(COL_CARD, 8, COL_BORDER, 1, act));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(act, 6);
        b.setLayoutParams(lp);
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                doAction(actionId);
                if (panelToHide != null) {
                    panelToHide.setVisibility(View.GONE);
                }
            }
        });
        return b;
    }

    private static LinearLayout makeSwitchRow(Activity act, String label, boolean def, final int cheatId, final List<Switch> listOut) {
        LinearLayout row = new LinearLayout(act);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setBackground(rounded(COL_CARD, 8, 0, 0, act));
        row.setPadding(dp(act, 10), dp(act, 6), dp(act, 10), dp(act, 6));
        LinearLayout.LayoutParams rLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rLp.topMargin = dp(act, 5);
        row.setLayoutParams(rLp);

        TextView lbl = new TextView(act);
        lbl.setText(label);
        lbl.setTextColor(Color.WHITE);
        lbl.setTextSize(12);
        lbl.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        final Switch sw = new Switch(act);
        sw.setChecked(def);
        sw.getThumbDrawable().setColorFilter(def ? COL_ACCENT_LT : Color.LTGRAY, PorterDuff.Mode.SRC_IN);
        sw.getTrackDrawable().setColorFilter(def ? COL_ACCENT : Color.DKGRAY, PorterDuff.Mode.SRC_IN);
        sw.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton buttonView, boolean isChecked) {
                sw.getThumbDrawable().setColorFilter(isChecked ? COL_ACCENT_LT : Color.LTGRAY, PorterDuff.Mode.SRC_IN);
                sw.getTrackDrawable().setColorFilter(isChecked ? COL_ACCENT : Color.DKGRAY, PorterDuff.Mode.SRC_IN);
                setCheat(cheatId, isChecked);
            }
        });
        listOut.add(sw);

        row.addView(lbl);
        row.addView(sw);
        return row;
    }

    private static LinearLayout makeSlider(final Activity act, String title, final int min, int max, int initVal, final String unit, final int mode, final FovView fovView) {
        LinearLayout box = new LinearLayout(act);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(rounded(COL_CARD, 8, COL_BORDER, 1, act));
        box.setPadding(dp(act, 10), dp(act, 8), dp(act, 10), dp(act, 8));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(act, 6);
        box.setLayoutParams(lp);

        LinearLayout top = new LinearLayout(act);
        top.setOrientation(LinearLayout.HORIZONTAL);

        TextView lbl = new TextView(act);
        lbl.setText(title);
        lbl.setTextColor(Color.WHITE);
        lbl.setTextSize(12);
        lbl.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        final TextView valTxt = new TextView(act);
        valTxt.setText(initVal + " " + unit);
        valTxt.setTextColor(COL_ACCENT_LT);
        valTxt.setTextSize(12);
        valTxt.setTypeface(Typeface.DEFAULT_BOLD);

        top.addView(lbl);
        top.addView(valTxt);
        box.addView(top);

        SeekBar sb = new SeekBar(act);
        sb.setMax(max - min);
        sb.setProgress(initVal - min);
        sb.getProgressDrawable().setColorFilter(COL_ACCENT, PorterDuff.Mode.SRC_IN);
        sb.getThumb().setColorFilter(COL_ACCENT_LT, PorterDuff.Mode.SRC_IN);
        LinearLayout.LayoutParams sbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sbLp.topMargin = dp(act, 4);
        sb.setLayoutParams(sbLp);

        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                int v = min + progress;
                valTxt.setText(v + " " + unit);
                if (mode == 0) {
                    setAirbrakeSpeed((float) v);
                } else if (mode == 1) {
                    setTpDistance((float) v);
                } else {
                    setFov((float) v);
                    if (fovView != null) fovView.setFovDeg((float) v);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });

        box.addView(sb);
        return box;
    }

    private static void buildUi(final Activity act) {
        final FrameLayout root = new FrameLayout(act);
        root.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        // FOV Circle overlay (non-touchable)
        final FovView fovView = new FovView(act);
        fovView.setLayoutParams(new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
        fovView.setVisibility(View.GONE);
        root.addView(fovView);

        // Watermark pill (top-right, non-touchable)
        final LinearLayout wm = new LinearLayout(act);
        wm.setOrientation(LinearLayout.HORIZONTAL);
        wm.setGravity(Gravity.CENTER_VERTICAL);
        wm.setBackground(rounded(Color.parseColor("#CC101118"), 8, COL_BORDER, 1, act));
        wm.setPadding(dp(act, 10), dp(act, 5), dp(act, 10), dp(act, 5));
        wm.setElevation(dp(act, 6));

        View wmBar = new View(act);
        wmBar.setBackgroundColor(COL_ACCENT);
        LinearLayout.LayoutParams barLp = new LinearLayout.LayoutParams(dp(act, 3), dp(act, 14));
        barLp.rightMargin = dp(act, 7);
        wmBar.setLayoutParams(barLp);

        TextView wmBrand = new TextView(act);
        wmBrand.setText("DOSTOYEVSKI");
        wmBrand.setTextColor(COL_ACCENT_LT);
        wmBrand.setTextSize(11);
        wmBrand.setTypeface(Typeface.DEFAULT_BOLD);

        TextView wmQuote = new TextView(act);
        wmQuote.setText("  |  Kimse yenilmez değildir.");
        wmQuote.setTextColor(Color.parseColor("#FFEAECEF"));
        wmQuote.setTextSize(11);

        wm.addView(wmBar);
        wm.addView(wmBrand);
        wm.addView(wmQuote);

        FrameLayout.LayoutParams wmLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END);
        wmLp.topMargin = dp(act, 14);
        wmLp.rightMargin = dp(act, 16);
        wm.setLayoutParams(wmLp);
        root.addView(wm);

        // Floating toggle pill: "D"
        final TextView fab = new TextView(act);
        fab.setText("D");
        fab.setTextColor(Color.WHITE);
        fab.setTextSize(15);
        fab.setTypeface(Typeface.DEFAULT_BOLD);
        fab.setGravity(Gravity.CENTER);
        fab.setWidth(dp(act, 42));
        fab.setHeight(dp(act, 42));
        fab.setBackground(rounded(COL_BG, 21, COL_ACCENT, 2, act));
        fab.setElevation(dp(act, 10));

        final FrameLayout.LayoutParams fabLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        fabLp.leftMargin = dp(act, 16);
        fabLp.topMargin = dp(act, 90);
        fab.setLayoutParams(fabLp);

        // Main panel
        final LinearLayout panel = new LinearLayout(act);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(rounded(COL_BG, 14, COL_ACCENT, 2, act));
        panel.setPadding(dp(act, 12), dp(act, 10), dp(act, 12), dp(act, 12));
        panel.setElevation(dp(act, 14));
        panel.setVisibility(View.GONE);

        FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(
                dp(act, 295),
                ViewGroup.LayoutParams.WRAP_CONTENT);
        panelLp.leftMargin = dp(act, 16);
        panelLp.topMargin = dp(act, 138);
        panel.setLayoutParams(panelLp);

        // Header
        LinearLayout header = new LinearLayout(act);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(act, 2), 0, dp(act, 2), dp(act, 8));

        TextView title = new TextView(act);
        title.setText("DOSTOYEVSKI");
        title.setTextColor(COL_ACCENT_LT);
        title.setTextSize(14);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView sub = new TextView(act);
        sub.setText("v3.0  ");
        sub.setTextColor(COL_MUTED);
        sub.setTextSize(11);

        TextView closeBtn = new TextView(act);
        closeBtn.setText("✕");
        closeBtn.setTextColor(COL_MUTED);
        closeBtn.setTextSize(16);
        closeBtn.setPadding(dp(act, 8), dp(act, 2), dp(act, 4), dp(act, 2));
        closeBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                panel.setVisibility(View.GONE);
            }
        });

        header.addView(title);
        header.addView(sub);
        header.addView(closeBtn);
        panel.addView(header);

        // Tab bar (4 tabs)
        LinearLayout tabBar = new LinearLayout(act);
        tabBar.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams tbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tbLp.bottomMargin = dp(act, 8);
        tabBar.setLayoutParams(tbLp);

        final TextView[] tabBtns = new TextView[4];
        String[] tabNames = { "Hileler", "Silah/Aim", "Teleport", "Ayarlar" };
        final LinearLayout[] tabPages = new LinearLayout[4];
        for (int i = 0; i < 4; i++) {
            tabBtns[i] = new TextView(act);
            tabPages[i] = new LinearLayout(act);
            tabPages[i].setOrientation(LinearLayout.VERTICAL);
        }

        for (int i = 0; i < 4; i++) {
            final int idx = i;
            TextView tb = tabBtns[i];
            tb.setText(tabNames[i]);
            tb.setTextSize(11);
            tb.setTypeface(Typeface.DEFAULT_BOLD);
            tb.setGravity(Gravity.CENTER);
            tb.setPadding(0, dp(act, 7), 0, dp(act, 7));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (i > 0) lp.leftMargin = dp(act, 4);
            tb.setLayoutParams(lp);
            tb.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    for (int j = 0; j < 4; j++) {
                        boolean sel = (j == idx);
                        tabPages[j].setVisibility(sel ? View.VISIBLE : View.GONE);
                        tabBtns[j].setBackground(rounded(sel ? COL_ACCENT : COL_TAB_OFF, 8, 0, 0, act));
                        tabBtns[j].setTextColor(sel ? Color.WHITE : COL_MUTED);
                    }
                }
            });
            tabBar.addView(tb);
        }
        panel.addView(tabBar);

        for (int i = 0; i < 4; i++) {
            boolean sel = (i == 0);
            tabBtns[i].setBackground(rounded(sel ? COL_ACCENT : COL_TAB_OFF, 8, 0, 0, act));
            tabBtns[i].setTextColor(sel ? Color.WHITE : COL_MUTED);
            tabPages[i].setVisibility(sel ? View.VISIBLE : View.GONE);
        }

        // Scrollable body
        ScrollView scroll = new ScrollView(act);
        scroll.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(act, 300)));

        FrameLayout contentHost = new FrameLayout(act);
        for (int i = 0; i < 4; i++) contentHost.addView(tabPages[i]);
        scroll.addView(contentHost);
        panel.addView(scroll);

        final List<Switch> allSwitches = new ArrayList<>();

        // --- TAB 0: Hileler ---
        tabPages[0].addView(makeSwitchRow(act, "Sınırsız Para (9.9M)", true, 0, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Bedava Alışveriş", true, 1, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Ölümsüzlük (God)", true, 2, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Açlık / Susuzluk Yok", true, 3, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Polis / Aranma Yok", true, 4, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "2x Hareket Hızı", false, 7, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Düşmeme (No Ragdoll)", true, 8, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "NPC Bloklayamaz", true, 9, allSwitches));
        tabPages[0].addView(makeSwitchRow(act, "Airbrake (Uçma)", false, 10, allSwitches));

        // --- TAB 1: Silah & Aim ---
        tabPages[1].addView(makeActionBtn(act, "Silah Ver (9mm + 99 Şarjör)", 9, null));
        tabPages[1].addView(makeActionBtn(act, "FOV'daki Herkesi Bum!", 10, null));
        tabPages[1].addView(makeSwitchRow(act, "Aimbot + Wallshot (FOV)", false, 11, allSwitches));
        tabPages[1].addView(makeSwitchRow(act, "Sınırsız Mermi (Inf Ammo)", true, 5, allSwitches));
        tabPages[1].addView(makeSwitchRow(act, "Sekmesiz Silah (No Recoil)", true, 6, allSwitches));
        tabPages[1].addView(makeSwitchRow(act, "Rapid Fire (Hızlı Ateş)", false, 12, allSwitches));
        tabPages[1].addView(makeSwitchRow(act, "Anti-Aim (Kamera Sabit)", false, 13, allSwitches));

        // FOV circle toggle (UI-only)
        LinearLayout fovRow = new LinearLayout(act);
        fovRow.setOrientation(LinearLayout.HORIZONTAL);
        fovRow.setGravity(Gravity.CENTER_VERTICAL);
        fovRow.setBackground(rounded(COL_CARD, 8, 0, 0, act));
        fovRow.setPadding(dp(act, 10), dp(act, 6), dp(act, 10), dp(act, 6));
        LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fLp.topMargin = dp(act, 5);
        fovRow.setLayoutParams(fLp);
        TextView fLbl = new TextView(act);
        fLbl.setText("FOV Çemberi Göster");
        fLbl.setTextColor(Color.WHITE);
        fLbl.setTextSize(12);
        fLbl.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        final Switch fovSw = new Switch(act);
        fovSw.setChecked(false);
        fovSw.getThumbDrawable().setColorFilter(Color.LTGRAY, PorterDuff.Mode.SRC_IN);
        fovSw.getTrackDrawable().setColorFilter(Color.DKGRAY, PorterDuff.Mode.SRC_IN);
        fovSw.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton buttonView, boolean isChecked) {
                fovSw.getThumbDrawable().setColorFilter(isChecked ? COL_ACCENT_LT : Color.LTGRAY, PorterDuff.Mode.SRC_IN);
                fovSw.getTrackDrawable().setColorFilter(isChecked ? COL_ACCENT : Color.DKGRAY, PorterDuff.Mode.SRC_IN);
                fovView.setVisibility(isChecked ? View.VISIBLE : View.GONE);
            }
        });
        fovRow.addView(fLbl);
        fovRow.addView(fovSw);
        tabPages[1].addView(fovRow);

        // --- TAB 2: Teleport & İlerleme ---
        tabPages[2].addView(makeActionBtn(act, "İleri Işınlan", 0, null));
        tabPages[2].addView(makeActionBtn(act, "+15m Yukarı Işınlan", 1, null));
        tabPages[2].addView(makeActionBtn(act, "Konum Kaydet", 2, null));
        tabPages[2].addView(makeActionBtn(act, "Kaydedilen Konuma Dön", 3, null));
        tabPages[2].addView(makeActionBtn(act, "Alıcıya Işınlan", 4, panel));
        tabPages[2].addView(makeActionBtn(act, "Motoru Getir", 5, null));
        tabPages[2].addView(makeActionBtn(act, "+1000 Saygınlık (Rep)", 6, null));
        tabPages[2].addView(makeActionBtn(act, "+6 Saat İleri", 7, null));
        tabPages[2].addView(makeActionBtn(act, "Geliştirici Menüsü (TestMenu)", 8, panel));

        // --- TAB 3: Ayarlar ---
        tabPages[3].addView(makeSlider(act, "Aimbot FOV", 5, 90, 30, "°", 2, fovView));
        tabPages[3].addView(makeSlider(act, "Airbrake Hızı", 5, 80, 25, "m/s", 0, null));
        tabPages[3].addView(makeSlider(act, "Işınlanma Mesafesi", 5, 100, 20, "m", 1, null));

        // Watermark toggle (UI-only)
        LinearLayout wmRow = new LinearLayout(act);
        wmRow.setOrientation(LinearLayout.HORIZONTAL);
        wmRow.setGravity(Gravity.CENTER_VERTICAL);
        wmRow.setBackground(rounded(COL_CARD, 8, 0, 0, act));
        wmRow.setPadding(dp(act, 10), dp(act, 6), dp(act, 10), dp(act, 6));
        LinearLayout.LayoutParams wLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        wLp.topMargin = dp(act, 5);
        wmRow.setLayoutParams(wLp);
        TextView wLbl = new TextView(act);
        wLbl.setText("Watermark Göster");
        wLbl.setTextColor(Color.WHITE);
        wLbl.setTextSize(12);
        wLbl.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        final Switch wmSw = new Switch(act);
        wmSw.setChecked(true);
        wmSw.getThumbDrawable().setColorFilter(COL_ACCENT_LT, PorterDuff.Mode.SRC_IN);
        wmSw.getTrackDrawable().setColorFilter(COL_ACCENT, PorterDuff.Mode.SRC_IN);
        wmSw.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton buttonView, boolean isChecked) {
                wmSw.getThumbDrawable().setColorFilter(isChecked ? COL_ACCENT_LT : Color.LTGRAY, PorterDuff.Mode.SRC_IN);
                wmSw.getTrackDrawable().setColorFilter(isChecked ? COL_ACCENT : Color.DKGRAY, PorterDuff.Mode.SRC_IN);
                wm.setVisibility(isChecked ? View.VISIBLE : View.GONE);
            }
        });
        wmRow.addView(wLbl);
        wmRow.addView(wmSw);
        tabPages[3].addView(wmRow);

        Button allOffBtn = new Button(act);
        allOffBtn.setText("Tüm Hileleri Kapat");
        allOffBtn.setAllCaps(false);
        allOffBtn.setTextColor(Color.WHITE);
        allOffBtn.setTextSize(12);
        allOffBtn.setTypeface(Typeface.DEFAULT_BOLD);
        allOffBtn.setBackground(rounded(Color.parseColor("#FF2E1A22"), 8, COL_ACCENT, 1, act));
        LinearLayout.LayoutParams offLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        offLp.topMargin = dp(act, 10);
        allOffBtn.setLayoutParams(offLp);
        allOffBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                for (Switch sw : allSwitches) {
                    if (sw.isChecked()) sw.setChecked(false);
                }
                if (fovSw.isChecked()) fovSw.setChecked(false);
            }
        });
        tabPages[3].addView(allOffBtn);

        // Drag + tap handler for fab
        fab.setOnTouchListener(new View.OnTouchListener() {
            private float downX, downY;
            private int startLeft, startTop;
            private boolean moved;

            @Override
            public boolean onTouch(View v, MotionEvent e) {
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                        downX = e.getRawX();
                        downY = e.getRawY();
                        startLeft = fabLp.leftMargin;
                        startTop = fabLp.topMargin;
                        moved = false;
                        return true;
                    case MotionEvent.ACTION_MOVE:
                        float dx = e.getRawX() - downX;
                        float dy = e.getRawY() - downY;
                        if (Math.abs(dx) > 8 || Math.abs(dy) > 8) {
                            moved = true;
                        }
                        fabLp.leftMargin = Math.max(0, startLeft + (int) dx);
                        fabLp.topMargin = Math.max(0, startTop + (int) dy);
                        fab.setLayoutParams(fabLp);
                        return true;
                    case MotionEvent.ACTION_UP:
                        if (!moved) {
                            panel.setVisibility(
                                    panel.getVisibility() == View.VISIBLE ? View.GONE : View.VISIBLE);
                        }
                        return true;
                }
                return false;
            }
        });

        root.addView(fab);
        root.addView(panel);
        act.addContentView(root, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
    }
}
