package radar;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;
import android.view.ViewGroup;

public class Radar extends View {
    static final float JANGKAUAN = 40f;  // meter dari tengah ke tepi radar

    static native void ambil(float[] data);

    private final float[] data = new float[68];
    private final Paint cat = new Paint(Paint.ANTI_ALIAS_FLAG);

    Radar(Context c) { super(c); }

    public static void pasang(final Activity a) {
        System.loadLibrary("radar");
        a.getWindow().getDecorView().post(new Runnable() {
            public void run() {
                a.addContentView(new Radar(a), new ViewGroup.LayoutParams(-1, -1));
            }
        });
    }

    @Override
    protected void onDraw(Canvas k) {
        ambil(data);
        float dp = getResources().getDisplayMetrics().density;
        float r = 55 * dp, x = getWidth() / 2f, y = r + 8 * dp;

        cat.setStyle(Paint.Style.FILL);
        cat.setColor(0x88000000);
        k.drawCircle(x, y, r, cat);
        cat.setStyle(Paint.Style.STROKE);
        cat.setStrokeWidth(dp);
        cat.setColor(0x66FFFFFF);
        k.drawCircle(x, y, r, cat);
        k.drawCircle(x, y, r / 2, cat);

        cat.setStyle(Paint.Style.FILL);
        cat.setColor(0xFFFFFFFF);  // mobil kita
        k.drawRect(x - 3 * dp, y - 6 * dp, x + 3 * dp, y + 6 * dp, cat);

        for (int i = 0; i < (int) data[3]; i++) {
            float kanan = data[4 + i * 2] / JANGKAUAN, depan = data[5 + i * 2] / JANGKAUAN;
            float jarak = (float) Math.sqrt(kanan * kanan + depan * depan);
            float s = jarak > 0.92f ? 0.92f / jarak : 1f;  // yang jauh menempel di tepi
            cat.setColor(jarak > 0.92f ? 0x99FFC929 : 0xFFFF4540);
            k.drawCircle(x + kanan * s * r, y - depan * s * r, 4 * dp, cat);
        }

        cat.setColor(0xFFFFFFFF);
        cat.setTextSize(10 * dp);
        cat.setTextAlign(Paint.Align.CENTER);
        k.drawText("s:" + (int) data[0] + " mobil:" + (int) data[1] + " saya:" + (int) data[2],
                x, y + r + 12 * dp, cat);
        postInvalidateDelayed(33);
    }
}
