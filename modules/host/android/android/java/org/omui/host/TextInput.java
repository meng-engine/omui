package org.omui.host;

import android.content.Context;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

/** The view an input method writes into: a point in size, holding no text. What is composed and committed goes on. */
final class TextInput extends View {
    TextInput(Context context) {
        super(context);
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    @Override
    public boolean onCheckIsTextEditor() {
        return true;
    }

    @Override
    public InputConnection onCreateInputConnection(EditorInfo info) {
        info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        info.imeOptions = EditorInfo.IME_ACTION_NONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
        return new BaseInputConnection(this, false) {
            private String composed = "";

            @Override
            public boolean setComposingText(CharSequence text, int cursor) {
                composed = text.toString();
                Host.composing(composed);
                return true;
            }

            @Override
            public boolean commitText(CharSequence text, int cursor) {
                composed = "";
                Host.composing("");
                write(text.toString());
                return true;
            }

            @Override
            public boolean finishComposingText() {
                if (composed.isEmpty()) return true;
                String done = composed;
                composed = "";
                Host.composing("");
                write(done);
                return true;
            }

            @Override
            public boolean deleteSurroundingText(int before, int after) {
                for (int i = 0; i < before; i++) Host.pressed(KeyEvent.KEYCODE_DEL);
                for (int i = 0; i < after; i++) Host.pressed(KeyEvent.KEYCODE_FORWARD_DEL);
                return true;
            }

            @Override
            public boolean performEditorAction(int action) {
                Host.pressed(KeyEvent.KEYCODE_ENTER);
                return true;
            }

            // A line's end is the Enter key, as on a keyboard.
            private void write(String text) {
                int from = 0;
                for (int i = 0; i < text.length(); i++) {
                    if (text.charAt(i) != '\n') continue;
                    if (i > from) Host.committed(text.substring(from, i));
                    Host.pressed(KeyEvent.KEYCODE_ENTER);
                    from = i + 1;
                }
                if (from < text.length()) Host.committed(text.substring(from));
            }
        };
    }
}
