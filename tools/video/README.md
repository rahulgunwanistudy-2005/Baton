# The demo video

These scripts make `build-video/baton-demo.mp4`: slides, one uncut take of the live demo on QNX,
a spoken narration and burned-in captions. The words are in [script.json](script.json).

You need a Mac with Google Chrome, ffmpeg and the "Ava (Premium)" voice (System Settings,
Accessibility, Spoken Content). Then:

```sh
npm ci
node render-slides.mjs      # slides.html to build-video/slides/*.png
node record.mjs             # the live take, from QNX in QEMU
node assemble.mjs           # build-video/baton-demo.mp4 and captions.srt
```

Before `record.mjs`, start the QNX image with `scripts/qnx-qemu.sh aarch64le` and the demo with
`BATON_TIMEOUT_US=5000 /system/baton/demo.sh /system/baton`. It must start from version 1 on
both lanes. The take is real time and unedited. If a narration line runs past its part of the
take, `assemble.mjs` says so; move the cut points in `script.json`.
