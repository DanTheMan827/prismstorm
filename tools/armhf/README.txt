Prism Storm - ARM Linux build (armhf, Mali GPU, OpenGL ES 2, fullscreen)

Built with: Buildroot 2015.11.1 toolchain, GCC 4.9.3, glibc 2.22, SDL 2.0.14
Renderer:   built-in OpenGL ES 2 back end (SDL 2.0.14 predates SDL_RenderGeometry)

Run:  ./run.sh            (starts fullscreen; ./run.sh --windowed for a window)

lib/        SDL2, libstdc++, libgcc_s, ALSA, udev, libsamplerate, and the Mali driver (libEGL/libGLESv2/libUMP)
lib/glibc/  glibc 2.22 + its loader; run.sh uses them by default so the bundle doesn't depend on the device's libc

If the device already has a working Mali driver, PRISM_SYSTEM_GPU=1 ./run.sh uses it instead of the bundled copy
(a GPU userspace driver must match the kernel's Mali driver version).
High score is saved under SDL's pref path: ~/.local/share/PrismStorm/PrismStorm/hiscore.txt

Controllers: put a controllerdb.txt (SDL_GameControllerDB format) next to the prismstorm binary, or point
PRISM_CONTROLLERDB at one, and its mappings are loaded at startup.
  Move: left stick / D-pad   Aim+fire: right stick / face buttons   Bomb: L / R   Pause: Start
