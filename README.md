# Korbelo

A mobile 3D modeling, sculpting, and painting studio for Android, built with a custom **C++20 + OpenGL ES 3.0** native engine and a **Kotlin** studio interface (`v0.1.0`).

---

## Features

- **Working Modes:** Object, Edit (Vertex / Edge / Face), Sculpt, and Paint.
- **Primitives:** Cube, Sphere, Cylinder, Cone, Plane, and Torus.
- **Mesh Editing Tools:**
  - Extrude, Inset, Bevel, Knife / Connect Cut, Loop Cut, Subdivide, and Bridge
  - Circle (LoopTools: Regular, Project, Flatten), To Sphere, Smooth, Decimate, and Triangulate
  - Merge (At Center / By Distance), Fill, Dissolve, Duplicate, Join, and Separate
- **Selection & Transform:**
  - Box and Brush selection
  - Select Loop, Edge Ring, Linked, Grow, Shrink, All, Invert, and Clear
  - Move, Rotate, Scale with numeric XYZ panel, Snap, Fine precision, Median / Individual pivot, and Origin tools (Geometry, Bottom, World)
- **Modifiers & Shading:**
  - Mirror X (with Apply)
  - Solidify (with Apply)
  - Subdivision Surface (Catmull-Clark & Simple, Levels, Edge Crease, Apply)
  - Smooth and Auto Smooth shading
- **Sculpting:**
  - Draw, Grab, Smooth, Inflate, Flatten, and Crease brushes
  - Add / Subtract polarity, X Symmetry, Radius, and Strength controls
- **Painting & Palette:**
  - Face painting with custom HSV and `#RRGGBB` palette swatches
- **Project & Export:**
  - Native `.myb` project save/open with auto-save
  - Export to **GLB** (PNG texture atlas or `COLOR_0` vertex colors) and **OBJ**
- **Studio Interface & Input:**
  - Landscape studio layout with X-Ray and Wireframe modes
  - Perspective / Orthographic camera presets (Front, Back, Left, Right, Top, Bottom, Focus)
  - Pie Menu and Blender-style Context Menu
  - Samsung S Pen Remote Action and stylus button menu support
  - Undo / Redo history with configurable step limit
  - 4 themes (**Korbelo Dark**, **Blender Classic**, **Studio Light**, **Midnight**) and 5 accent colors (Teal, Indigo, Amber, Blue, Rose)
  - English (`EN`) and Turkish (`TR`) localization

---

## Architecture

```text
app/src/main/
├── cpp/                          # C++20 native 3D engine (JNI + OpenGL ES 3.0)
│   ├── CMakeLists.txt
│   ├── Engine.h / Engine.cpp     # Core engine orchestration & tools
│   ├── Renderer.h / Renderer.cpp # OpenGL ES 3.0 rendering pipeline
│   ├── Mesh.h / Mesh.cpp         # Half-edge/mesh data structures & operations
│   ├── Scene.h / Scene.cpp       # Scene graph & object management
│   ├── Camera.h / Camera.cpp     # Orbit/pan/zoom, perspective & ortho camera
│   ├── Exporter.h / Exporter.cpp # GLB (atlas / vertex color) & OBJ exporters
│   ├── ProjectIO.h / ProjectIO.cpp # Binary .myb serialization
│   ├── Types.h / VecMath.h       # Shared types & math helpers
│   ├── jni_bridge.cpp            # Kotlin ↔ C++ JNI bridge
│   └── tests/test_core.cpp       # Desktop C++ unit tests
└── java/com/korbelo/app/       # Kotlin Android UI layer
    ├── MainActivity.kt
    ├── ViewportGLSurfaceView.kt
    ├── EngineBridge.kt
    ├── PieMenuOverlayView.kt
    ├── ContextMenuOverlayView.kt
    ├── SelectionBoxOverlayView.kt
    ├── ScrubNumberView.kt
    ├── StudioTheme.kt
    └── AppPreferences.kt
```

---

## Tech Stack & Requirements

- **Android:** `minSdk 28`, `targetSdk 36`, `compileSdk 37` (`arm64-v8a`)
- **Native:** C++20, Android NDK, CMake `3.22.1+`, OpenGL ES `3.0` (`GLESv3`, `EGL`)
- **JVM / Build:** JDK 17, Gradle `9.1.0`, Android Gradle Plugin `9.0.1`
- **Dependencies:** AndroidX Core KTX `1.15.0`, AppCompat `1.7.0`, Material Components `1.12.0`

---

## Building

### Android App
Open the repository root in **Android Studio** and let Gradle sync, then build/run the `app` configuration on an `arm64-v8a` device or emulator supporting OpenGL ES 3.0.

> **Note:** Only `gradle/wrapper/gradle-wrapper.properties` is currently tracked (the `gradlew` / `gradlew.bat` scripts are not included yet).

### Desktop C++ Host Unit Tests
The core mesh, scene, camera, exporter, and project I/O modules can be compiled and tested on desktop without the Android SDK:

```bash
cmake -S app/src/main/cpp -B build-host-tests -DKORBELO_HOST_TESTS=ON
cmake --build build-host-tests
```

---

## License

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see the [LICENSE](LICENSE) file for details.
