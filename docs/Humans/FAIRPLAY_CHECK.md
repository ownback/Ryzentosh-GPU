# FairPlay check (Step 0 of RB-0004d)

About 15 minutes, on the system as it is booted now. No boot, no system settings, nothing to install. Line 3 changes the playback quality inside the TV app; set it back afterwards. Don't write down account names, passwords, e-mail addresses or exact titles you don't want shared.

For each line, note one word: **plays**, **black**, **error** (copy the message), or **no sound**.

| # | Do this | Result |
|---|---|---|
| 1 | Apple Music: play a song from the subscription catalogue for 20 s | |
| 2 | TV app: play a purchased or subscribed movie for 30 s, quality on automatic (in the TV app's playback settings; the exact menu name may differ) | |
| 3 | TV app: same movie again, quality set to HD | |
| 4 | TV app: 4K title, if the TV app offers one (**no 4K offer is not a failure**; note "not offered") | |
| 5 | Safari: a title on tv.apple.com for 30 s (note the resolution if it's visible) | |
| 6 | Safari: a Netflix title for 30 s (Control-Option-Shift-D shows the resolution; write it down) | |
| 7 | QuickTime: any ordinary 4K video file that isn't protected (control: is video decoding fine?) | |

Then run this (it only reads the system log; look through the output before sending it and delete anything private: account names or numbers, e-mail addresses, web addresses, content IDs). Send it to the Lead, don't post it on GitHub:

```
/usr/bin/log show --last 30m --style compact --predicate '(subsystem BEGINSWITH "com.apple.coremedia") OR (process == "VTDecoderXPCService")' 2>/dev/null | grep -iE 'fairplay|fps|-[0-9]{5}|error' | tail -60
```

What the answers mean:
- **Everything plays:** today's setup (VermilionTrust + AMFIPass) doesn't block protected playback, and no boots are needed for it. It says nothing about other AMFI settings.
- **Only protected video fails, line 7 works:** the next step is one test boot. The cause can be the graphics driver (HDCP), the missing T2 chip or AMFI.
- **Protected audio (line 1) fails:** that alone doesn't point to AMFI. Check subscription, network and whether this Mac is authorized first.
- **Line 7 fails:** video decoding itself has a problem, so the other video lines can't be judged.

Details: [RB-0004d](../LLMs/re/RB-0004d-fairplay-requirements.md).
