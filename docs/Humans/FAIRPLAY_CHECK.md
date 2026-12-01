# FairPlay check (Step 0 of RB-0004d)

About 15 minutes, on the system as it is booted now. No boot, no setting changes, nothing to install. Don't write down account names, passwords, e-mail addresses or exact titles you don't want shared.

For each line, note one word: **plays**, **black**, **error** (copy the message), or **no sound**.

| # | Do this | Result |
|---|---|---|
| 1 | Apple Music: play a song from the subscription catalogue for 20 s | |
| 2 | TV app: play a purchased or subscribed movie for 30 s (Settings → Quality: Auto) | |
| 3 | TV app: same movie again, quality set to HD | |
| 4 | TV app: 4K title, if the TV app offers one | |
| 5 | Safari: a title on tv.apple.com for 30 s | |
| 6 | Safari: a Netflix title for 30 s (Control-Option-Shift-D shows the resolution; write it down) | |
| 7 | QuickTime: any ordinary 4K video file that isn't protected (control: is video decoding fine?) | |

Then run this (it only reads the system log; look through the output before sending it, and delete anything private):

```
/usr/bin/log show --last 30m --style compact --predicate '(subsystem BEGINSWITH "com.apple.coremedia") OR (process == "VTDecoderXPCService")' 2>/dev/null | grep -iE 'fairplay|fps|-[0-9]{5}|error' | tail -60
```

What the answers decide: if protected playback works, the AMFI relaxation is not the problem (RB-0004d hypothesis H0) and no boots are needed. If only protected video fails and line 7 works, the next step is one test boot. Details: [RB-0004d](../LLMs/re/RB-0004d-fairplay-requirements.md).
