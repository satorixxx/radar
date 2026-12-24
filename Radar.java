package radar;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;
import android.view.ViewGroup;

public class Radar extends View {
    static final float JANGKAUAN = 80f;  // meter dari tengah ke tepi radar

    static native void ambil(float[] data);

    private final float[] data = new float[100];
    private final Paint cat = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final Path bentuk = new Path();

    Radar(Context c) { super(c); }

    public static void pasang(final Activity a) {
        System.loadLibrary("radar");
        a.getWindow().getDecorView().post(new Runnable() {
            public void run() {
                a.addContentView(new Radar(a), new ViewGroup.LayoutParams(-1, -1));
            }
        });
    }

    // Bentuk panah, ujungnya menunjuk arah hadap mobil
    private void panah(Canvas k, float x, float y, float sudut, float u, int warna) {
        bentuk.rewind();
        bentuk.moveTo(0, -u);
        bentuk.lineTo(0.94f * u, u);
        bentuk.lineTo(0, 0.44f * u);
        bentuk.lineTo(-0.94f * u, u);
        bentuk.close();
        cat.setStyle(Paint.Style.FILL);
        cat.setColor(warna);
        k.save();
        k.translate(x, y);
        k.rotate(sudut);
        k.drawPath(bentuk, cat);
        k.restore();
    }

    @Override
    protected void onDraw(Canvas k) {
        postInvalidateDelayed(33);
        ambil(data);
        int jml = (int) data[3];
        boolean ada = false;
        for (int i = 0; i < jml; i++) {
            if (Math.hypot(data[4 + i * 3], data[5 + i * 3]) <= JANGKAUAN) ada = true;
        }
        if (!ada) return;  // sembunyikan kalau tidak ada mobil dalam jangkauan

        float dp = getResources().getDisplayMetrics().density;
        float r = 55 * dp;
        float x = getWidth() - getHeight() * 0.50f;  // di kiri speedometer
        float y = r + 8 * dp;

        cat.setStyle(Paint.Style.FILL);
        cat.setColor(0x88000000);
        k.drawCircle(x, y, r, cat);
        cat.setStyle(Paint.Style.STROKE);
        cat.setStrokeWidth(dp);
        cat.setColor(0x66FFFFFF);
        k.drawCircle(x, y, r, cat);
        k.drawCircle(x, y, r / 2, cat);

        panah(k, x, y, 0, 7 * dp, 0xFFFFFFFF);  // mobil kita
        for (int i = 0; i < jml; i++) {
            float kanan = data[4 + i * 3] / JANGKAUAN, depan = data[5 + i * 3] / JANGKAUAN;
            if (Math.hypot(kanan, depan) > 1) continue;
            panah(k, x + kanan * r * 0.92f, y - depan * r * 0.92f, data[6 + i * 3], 6 * dp, 0xFFFF4540);
        }
    }
}
