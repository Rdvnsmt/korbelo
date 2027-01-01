# Korbelo

A mobile 3D modeling, sculpting, and painting studio for Android, built with a custom **C++20 + OpenGL ES 3.0** native engine and a **Kotlin** studio interface (`v0.2.1`).

> **Download APK:** Get the latest pre-release build from [GitHub Releases](https://github.com/Rdvnsmt/korbelo/releases) *(early alpha — bug reports and feedback welcome!)*.

![Korbelo Demo](docs/demo.gif)

---

## Features

- **Working Modes:** Object, Edit (Vertex / Edge / Face), Sculpt, and Paint.
- **Primitives:** Cube, Sphere, Cylinder, Cone, Plane, and Torus.
- **Mesh Editing Tools:**
  - Extrude, Inset, Bevel, Knife / Connect Cut, Loop Cut, Subdivide, and Bridge
  - Continuous `Multi` mode for Knife Cut and Loop Cut
  - Circle (LoopTools: Regular, Project, Flatten), To Sphere, Smooth, Decimate, Triangulate, and `Tris → Quads`
  - `Grid Fill` (Coons-patch fill for even closed loops and n-gon caps)
  - Merge (At Center / By Distance), Fill, Dissolve, Duplicate, Join, and Separate
- **Selection & Transform:**
  - Box and Brush selection
  - Select Loop, Edge Ring, Linked, Grow, Shrink, All, Invert, and Clear
  - Move, Rotate, Scale with numeric XYZ panel, Snap, Fine precision, Median / Individual pivot, and Origin tools (Geometry, Bottom, World)
- **Modifiers & Shading:**
  - Mirror X (with Apply)
  - Solidify (with flat open-rim projection and Apply)
  - Subdivision Surface (Catmull-Clark & Simple, Levels, Edge Crease, Apply)
  - Array Modifier (Count, Offset X/Y/Z, Apply)
  - Shading Modes: Clay, Silver MatCap, Ceramic MatCap, and Face Orientation
  - Reference Image Plane (Front / Right / Top)
  - Smooth and Auto Smooth shading
- **Sculpting:**
  - Draw, Grab, Smooth, Inflate, Flatten, Crease, Clay Strips, Pinch, and Mask (+ Clear Mask) brushes
  - Conformal uniform `Remesh`
  - Add / Subtract polarity, X Symmetry, Radius, and Strength controls
- **Painting & Palette:**
  - Face painting with custom HSV and `#RRGGBB` palette swatches
- **Project, Import & Export:**
  - Import **GLB**, embedded **glTF** (base64), and **OBJ** via Android SAF with lightweight UV + `baseColorTexture` preview
  - Native `.myb` project save/open (v4, backward-compatible) with auto-save
  - Export to **GLB** (PNG texture atlas or `COLOR_0` vertex colors) and **OBJ**
- **Studio Interface & Input:**
  - Landscape studio layout with X-Ray, Wireframe modes, and live **FPS / frame time HUD**
  - Mini **Orientation Gizmo** and Perspective / Orthographic camera presets (Front, Back, Left, Right, Top, Bottom, Focus)
  - Pie Menu and Blender-style Context Menu
  - Redesigned Samsung S Pen Remote Action and stylus button menu across all modes (including Sculpt)
  - 2-finger Undo / 3-finger Redo history with configurable step limit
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
│   ├── Importer.h / Importer.cpp # GLB, embedded glTF & OBJ importers
│   ├── ProjectIO.h / ProjectIO.cpp # Binary .myb serialization
│   ├── Types.h / VecMath.h       # Shared types & math helpers
│   ├── jni_bridge.cpp            # Kotlin ↔ C++ JNI bridge
│   └── tests/test_core.cpp       # Desktop C++ unit tests
└── java/com/korbelo/app/       # Kotlin Android UI layer
    ├── MainActivity.kt
    ├── ViewportGLSurfaceView.kt
    ├── EngineBridge.kt
    ├── OrientationGizmoView.kt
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

## Korbelo Creative Suite

| App | Description | Download |
|---|---|---|
| **[Korbelo](https://github.com/Rdvnsmt/korbelo)** | 3D Modeling & Sculpting (C++20 / OpenGL ES 3.0) | [Releases](https://github.com/Rdvnsmt/korbelo/releases) |
| **[Korbelo Paint](https://github.com/Rdvnsmt/korbelo-paint)** | 3D PBR Texture Painting (C++20 / OpenGL ES 3.0) | [Releases](https://github.com/Rdvnsmt/korbelo-paint/releases) |
| **[Korbelo Draw](https://github.com/Rdvnsmt/korbelo-draw)** | 2D Digital Drawing & Painting (C++20 / OpenGL ES 3.0) | [Releases](https://github.com/Rdvnsmt/korbelo-draw/releases) |
| **[Korbelo Pixel](https://github.com/Rdvnsmt/korbelo-pixel)** | Pixel Art & Sprite Animation (Kotlin) | [Releases](https://github.com/Rdvnsmt/korbelo-pixel/releases) |

---

## License

This project is licensed under the **PolyForm Noncommercial License 1.0.0** — free for personal, educational, and non-commercial use; commercial use or redistribution for profit is prohibited without permission. See the [LICENSE](LICENSE) file for details.
