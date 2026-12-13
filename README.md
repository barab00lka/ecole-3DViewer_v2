# ecole-3DViewer_v2
A simple GTK4 + OpenGL 3D model viewer. 
Currently a work in progress.

## Development builds
Build dependencies:
 - a C++20 compiler toolchain (gcc / clang)
 - cmake 
 - ninja
 - pkgconf
 - gtkmm-4.0-dev 
      
Then just run:

```sh
git clone --recurse-submodules https://github.com/barab00lka/ecole-3DViewer_v2.git
cd ecole-3DViewer_v2/src
mkdir build && cd build
cmake -G Ninja -DBUILD_TESTS=ON .. && cmake --build .
```

for list of additional options: ` cmake --build . -t help `

## Release builds
Releases are built in a Fedora container, so for this you need either Docker or Podman installed
### Linux GNU libc

```sh
./build-release.sh linux-glibc
```

### Experimental native build for Windows x86_64

```sh
./build-release.sh windows
```
> [!NOTE]
> A Fedora container image with Mingw toolchain will be created and used for the build. You need ~2.5G free space for it.
> An archive with a PE executable (3DViewer.exe) and all needed DLLs will be created in build directory on the host
> You might need to turn off Defender if you get DLL errors when running the app  

## Screenshots
[![Screenshot](screenshots/image.jpg)](screenshots/image.jpg)
[![Screenshot](screenshots/ak.jpg)](screenshots/ak.jpg)
[![Screenshot](screenshots/render-example.jpg)](screenshots/render-example.jpg)

## Usage

```sh
./3DViewer
```
> [!NOTE]
> By default config is saved in $XDG_CONFIG_HOME/3DViewer.ini but config location can be overriden if launched with -c/--config flag

## Features:
 - loading meshes from Waveform .obj file
 - making screenshots and 5 second GIF screencasts of the scene
 - multi-threaded render of the scene using ray-tracing with user specified resolution (upto 1920x1440) (experimental)
 - autosave of current scene to user specified json file for persistence
 - viewer position controls via touchpad / mouse (keybinds will be familiar to those who used Blender)
 - translating and uniform-scaling the model
 - orthographic / perspective projection toggle
 - lighting with flat shading or smooth shading (Phong)
 - user specified material properties for each object in the scene
