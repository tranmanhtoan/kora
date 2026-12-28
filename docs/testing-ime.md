# Testing Vietnamese input

## What the automated test covers

`test_ime` types a fixed table of Vietnamese words into the composer, the sidebar search, the search inside a chat,
a poll question, a poll option and the bank account holder field, and compares the field with the table. It uses Telex
and VNI key sequences in the form UniKey and EVKey send them (Backspace followed by Unicode characters), at 8 keys a
second and in bursts. On Windows it also imitates the composition handling of Qt's input context.

It does not run UniKey, EVKey or the Windows Vietnamese keyboard. On Windows the same sequences can also be sent as
window messages to the test's own window:

    test_ime.exe --native testKeySequences

A `--sendinput` mode sends them with `SendInput`. Run it only when you do not touch the keyboard or mouse; it stops as
soon as its window is not in front:

    test_ime.exe --sendinput testKeySequences

## Manual check with the real programs

Do it once with UniKey and once with EVKey, each with Telex and with VNI. Type this sentence quickly, in one go:

> Tiếng Việt đường dài, người không chào bạn được nhớ mười quá hỏi ngã ăn Đà nghiêng khuỷu giữ thuở rồi lắm ấy hoàn đỡ.

The text on screen must match it exactly: no missing, doubled or leftover letter.

- [ ] Message box: type, send, and compare the sent message.
- [ ] Message box in a group: type `@`, keep typing a name while the list is open, pick it, type the sentence.
- [ ] Message box: make a word bold (Ctrl+B) and keep typing after it.
- [ ] Message box: select a word in the middle and type over it.
- [ ] Message box: undo (Ctrl+Z) a few times, redo (Ctrl+Y), keep typing.
- [ ] Message box: type half a word, click the search box, type, click back, type.
- [ ] Message box: click the message list, then start typing without clicking the box.
- [ ] Message box: type and switch chat at once (Ctrl+Tab), come back: the draft is complete.
- [ ] Sidebar search, search inside a chat, contact search, add friend, create poll, settings text fields.
- [ ] With the Windows Vietnamese keyboard (Telex): while a word is still underlined, click Send, press Shift+Enter,
      and click "Thêm" for a new poll option. Each word must appear exactly once.

If something is wrong, write down the program and version, the input method, its options (spell check, "use clipboard",
browser autocomplete fix), the field, what you typed and what appeared.
