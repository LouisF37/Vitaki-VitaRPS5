# The menus on a PC

Runs the screens of VitaPlay, their own code, without a Vita: to look at them while changing them, and to make sure
none stops the app.

```sh
./tools/ui-preview/build.sh     # once, and after a change; fetches the headers of the Vita's system the first time
./tools/ui-preview/walk.sh      # every screen, then buttons at random; the pictures go to build-ui-preview/shots
cd build-ui-preview && ./preview tabs shots 1     # one scenario: name, folder, consoles (0 none, 1 two, 2 away)
```

- `preview.c`: the frames of the main loop, the made-up consoles, the scenarios.
- `vita2d_shim.c`: vita2d, drawn by the processor; it does not say what a drawing costs on the Vita.
- `sdk_shim.c`: the clock, the buttons, the touch screen, the keyboard.
- `mkstubs.py`: a stub for everything else that is asked for.

What it does not show: the speed, the colours of the Vita's screen, a stream. Names and addresses in it are made up.
