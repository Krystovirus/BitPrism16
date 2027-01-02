// SPDX-License-Identifier: GPL-3.0-only
package app.mdcompanion.host;

import android.annotation.SuppressLint;
import android.content.Context;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.KeyEvent;
import android.view.WindowInsets;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;

/** The text field for Android's keyboard. It is invisible: the program shows its text. */
@SuppressLint({"ViewConstructor", "AppCompatCustomView"})
final class Typing extends EditText {
    private final InputMethodManager keyboard;
    private boolean open;
    private boolean shown;

    Typing(Context context) {
        super(context);
        keyboard = context.getSystemService(InputMethodManager.class);
        setSingleLine();
        setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        // Without these flags the keyboard covers the whole of a wide screen.
        setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        setAlpha(0);
        setFocusable(false);
        addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence text, int start, int count, int after) {}

            @Override
            public void onTextChanged(CharSequence text, int start, int before, int count) {}

            @Override
            public void afterTextChanged(Editable text) {
                tell(false);
            }
        });
        setOnEditorActionListener((view, action, event) -> {
            if (event == null || event.getAction() == KeyEvent.ACTION_DOWN) done();
            return true;
        });
    }

    boolean isOpen() {
        return open;
    }

    void open(String text) {
        open = false;
        setText(text);
        setSelection(length());
        open = true;
        setFocusableInTouchMode(true);
        requestFocus();
        post(() -> keyboard.showSoftInput(this, 0));
    }

    void close() {
        open = false;
        shown = false;
        keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
        setFocusable(false);
    }

    void done() {
        tell(true);
        close();
    }

    private void tell(boolean done) {
        if (open) Native.typed(Files.bytes(getText().toString()), done);
    }

    /** Detects that the player closed the keyboard with its own button or gesture. */
    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        boolean now = insets.isVisible(WindowInsets.Type.ime());
        boolean gone = shown && !now;
        shown = now;
        if (open && gone) done();
        return super.onApplyWindowInsets(insets);
    }
}
