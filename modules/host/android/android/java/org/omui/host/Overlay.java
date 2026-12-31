package org.omui.host;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.WindowManager;
import android.view.animation.LinearInterpolator;
import android.view.animation.OvershootInterpolator;
import android.widget.ImageView;

/**
 * A round over other applications and, when it is held, a card in a window about it, beneath the round's: the round stays
 * where it is, seen and touched as ever. The round is carried by a finger and left at the nearer side; a tap and a hold
 * are told, and so is where the card is touched. Their pictures are given: nothing here draws the interface but the ring
 * a hold fills.
 */
final class Overlay {
    static final int TAPPED = 0, HELD = 1, CARD = 2, OUTSIDE = 3, CARRIED = 4;
    private static final long RING_AFTER_MILLIS = 200;  // still for so long, the ring begins
    private static final long HOLD_MILLIS = 800;        // … and takes so long, after which it is held
    private static final long TAP_MILLIS = 350;         // let go sooner than this is still a tap
    private static final long REST_MILLIS = 4000;  // left alone for, the round fades
    private static final float SWOLLEN = 1.16f;    // how large its picture is under a finger (the window has the room)
    private static final float RESTED = 0.7f;  // over a dark wallpaper as over a light one

    private final Context context;
    private final WindowManager windows;
    private Round round;
    // Always there beneath the round, as large as a card's window and placed about the round: unseen (alpha 0, which
    // lets touches through to others) and untouched while no card is open. It is only shown, never moved to be shown:
    // the system would animate that.
    private ImageView card;
    private boolean cardShown;
    private WindowManager.LayoutParams at, cardAt;

    Overlay(Context context) {
        this.context = context;
        windows = (WindowManager) context.getSystemService(Context.WINDOW_SERVICE);
    }

    private static WindowManager.LayoutParams window(int width, int height, int flags) {
        WindowManager.LayoutParams out = new WindowManager.LayoutParams(width, height, WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | flags, PixelFormat.TRANSLUCENT);
        out.gravity = Gravity.TOP | Gravity.LEFT;
        return out;
    }

    void round(Bitmap face, int ring, int wide, int high) {
        if (round == null) {
            // (Added first: windows of one kind are stacked in the order they come, so the card's is beneath.)
            card = new ImageView(context);
            cardAt = window(wide, high, WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE);
            cardAt.alpha = 0;
            cardShown = false;
            card.setOnTouchListener((view, event) -> {
                if (event.getActionMasked() == MotionEvent.ACTION_OUTSIDE) Host.overlayed(OUTSIDE, 0, 0);
                if (event.getActionMasked() == MotionEvent.ACTION_UP) Host.overlayed(CARD, event.getX(), event.getY());
                return true;
            });
            round = new Round(context);
            at = window(face.getWidth(), face.getHeight(), 0);
            at.x = context.getResources().getDisplayMetrics().widthPixels - face.getWidth();
            at.y = context.getResources().getDisplayMetrics().heightPixels / 2;
            round.set(face, ring);
            aboutRound();
            windows.addView(card, cardAt);
            windows.addView(round, at);
        } else {
            round.set(face, ring);
            if (cardAt.width != wide || cardAt.height != high) {
                cardAt.width = wide;
                cardAt.height = high;
                aboutRound();
                windows.updateViewLayout(card, cardAt);
            }
        }
    }

    // The card's window lies along the round's outer edges, at the side and the half of the screen the round is at: as
    // the program lays the round out in the card's picture.
    private void aboutRound() {
        boolean right = at.x + at.width / 2 > context.getResources().getDisplayMetrics().widthPixels / 2;
        boolean low = at.y + at.height / 2 > context.getResources().getDisplayMetrics().heightPixels / 2;
        cardAt.x = right ? at.x + at.width - cardAt.width : at.x;
        cardAt.y = low ? at.y + at.height - cardAt.height : at.y;
    }

    // Each frame of what moves in a card is another picture; none: it is put away.
    void card(Bitmap picture) {
        if (card == null) return;
        card.setImageBitmap(picture);
        if (cardShown == (picture != null)) return;
        cardShown = picture != null;
        cardAt.alpha = cardShown ? 1 : 0;
        cardAt.flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                | (cardShown ? WindowManager.LayoutParams.FLAG_WATCH_OUTSIDE_TOUCH : WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE);
        windows.updateViewLayout(card, cardAt);
        if (!cardShown && round != null) round.stirred();
    }

    void remove() {
        if (card != null) windows.removeView(card);
        card = null;
        cardShown = false;
        if (round != null) windows.removeView(round);
        round = null;
    }

    private final class Round extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final int slop;
        private Bitmap face;
        private float held;  // how much of the ring is filled
        private ValueAnimator holding;
        private float downX, downY;
        private int startX, startY;
        private boolean carried, long_;
        private float swell = 1;  // how large the picture is drawn
        private ValueAnimator swelling;
        private final Runnable fade = () -> {
            if (!cardShown) animate().alpha(RESTED).setDuration(300).start();
        };

        // The picture grows or settles back, about its middle.
        private void swells(float to) {
            if (swelling != null) swelling.cancel();
            swelling = ValueAnimator.ofFloat(swell, to).setDuration(160);
            swelling.setInterpolator(new OvershootInterpolator());
            swelling.addUpdateListener(step -> {
                swell = (float) step.getAnimatedValue();
                invalidate();
            });
            swelling.start();
        }

        // The card's window goes where the round goes (unseen: a card open is put away as the round is taken).
        private void follow() {
            aboutRound();
            windows.updateViewLayout(card, cardAt);
        }

        // Whole now, and faded again once it has been left alone.
        void stirred() {
            removeCallbacks(fade);
            animate().alpha(1).setDuration(150).start();
            postDelayed(fade, REST_MILLIS);
        }

        Round(Context context) {
            super(context);
            slop = ViewConfiguration.get(context).getScaledTouchSlop();
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeCap(Paint.Cap.ROUND);
        }

        void set(Bitmap picture, int ring) {
            face = picture;
            paint.setColor(ring);
            paint.setStrokeWidth(picture.getWidth() / 20f);
            invalidate();
            stirred();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            if (face == null) return;
            canvas.save();
            canvas.scale(swell, swell, getWidth() / 2f, getHeight() / 2f);
            canvas.drawBitmap(face, 0, 0, null);
            canvas.restore();
            float edge = paint.getStrokeWidth() / 2;
            if (held > 0) canvas.drawArc(new RectF(edge, edge, getWidth() - edge, getHeight() - edge), -90, 360 * held, false, paint);
        }

        private void stopHolding() {
            if (holding != null) holding.cancel();
            holding = null;
            held = 0;
            invalidate();
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    stirred();
                    downX = event.getRawX();
                    downY = event.getRawY();
                    startX = at.x;
                    startY = at.y;
                    carried = false;
                    long_ = false;
                    swells(SWOLLEN);
                    holding = ValueAnimator.ofFloat(0, 1).setDuration(HOLD_MILLIS);
                    holding.setStartDelay(RING_AFTER_MILLIS);  // (not as it is being carried)
                    holding.setInterpolator(new LinearInterpolator());
                    holding.addUpdateListener(step -> {
                        held = (float) step.getAnimatedValue();
                        invalidate();
                        if (held >= 1 && !long_ && !carried) {
                            long_ = true;
                            stopHolding();
                            swells(1);
                            // (Which side and which half of the screen the round is at: where the card has room.)
                            int wide = getResources().getDisplayMetrics().widthPixels, high = getResources().getDisplayMetrics().heightPixels;
                            Host.overlayed(HELD, at.x + getWidth() / 2 > wide / 2 ? 1 : 0, at.y + getHeight() / 2 > high / 2 ? 1 : 0);
                        }
                    });
                    holding.start();
                    return true;
                case MotionEvent.ACTION_MOVE:
                    float byX = event.getRawX() - downX, byY = event.getRawY() - downY;
                    if (long_ || (!carried && Math.hypot(byX, byY) < slop)) return true;
                    if (!carried) {
                        carried = true;
                        stopHolding();
                        if (cardShown) Host.overlayed(CARRIED, 0, 0);
                    }
                    at.x = startX + (int) byX;
                    at.y = startY + (int) byY;
                    windows.updateViewLayout(this, at);
                    follow();
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    stopHolding();
                    swells(1);
                    if (carried) {
                        int wide = getResources().getDisplayMetrics().widthPixels;
                        ValueAnimator home = ValueAnimator.ofInt(at.x, at.x + getWidth() / 2 >= wide / 2 ? wide - getWidth() : 0).setDuration(220);
                        home.addUpdateListener(step -> {
                            if (round != this) return;
                            at.x = (int) step.getAnimatedValue();
                            windows.updateViewLayout(this, at);
                            follow();
                        });
                        home.start();
                    } else if (!long_ && event.getActionMasked() == MotionEvent.ACTION_UP && event.getEventTime() - event.getDownTime() < TAP_MILLIS) {
                        Host.overlayed(TAPPED, 0, 0);
                    }
                    return true;
                default:
                    return false;
            }
        }
    }
}
