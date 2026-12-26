nano_j2me 0.6.4 - Linux x86_64

Run ./nj2me to open the game library, or:
  ./nj2me --port sdl2 samples/keysdemo.jar
  ./nj2me --port sdl2 /path/to/your-game.jar

Optional acceleration: --graphics gles2 asks for the experimental GLES2 path.
The runtime calibrates it at startup and silently keeps the software renderer
when software is faster (on most desktop CPUs it is), so this flag never makes
a title slower by itself. The client exposes the same choice in its settings.

This binary targets glibc 2.17 or newer. Install your distribution's SDL2,
libcurl (libcurl.so.4, 7.85 or newer) and zlib runtime packages. SDL2 2.0.18
or newer is recommended. These libraries and their own dependencies are
provided by the operating system. The glibc symbol baseline was checked
statically (the highest required GLIBC symbol version is 2.17); the executable
was not tested on every older distribution.

The libretro core is shipped separately in nj2me-0.6.4-libretro-cores.zip.
Arch Linux users can install the packaged build from the AUR as nano-j2me.

The five sample MIDlets (samples/*.jar) are project-authored demos. Commercial
games, user worlds and RMS data are not included.

Fast VM snapshots are separate from in-game saves. Old snapshots holding a
Graphics3D instance cannot resume with the new depth representation; restart
the game and load its own save. Game JARs, world files and RMS are preserved.
Native network handles are not restored by snapshots.

Release details and source:
https://github.com/lucinhu/nano_j2me/releases/tag/v0.6.4
https://github.com/lucinhu/nano_j2me
