# 08-140 — Herramienta externa de extracción vídeo→movimiento

## A. Auditoría y decisiones

### Auditoría obligatoria

1. **Qué datos produce realmente MediaPipe (Pose Landmarker, validado 08-139)**
   - 33 landmarks por frame en dos espacios: `landmarks` normalizados de imagen (`x,y,z,visibility,presence`) y `world_landmarks` (`x,y,z,visibility,presence`).
   - `world_landmarks` documentados por MediaPipe en metros con origen en punto medio de caderas; 3D monocular estimada, no rotaciones articulares.
   - Timestamps por frame (VIDEO mode). En 08-139: 194/194 frames detectados, 0 errores, CPU full/lite/heavy.

2. **Qué estructura exige actualmente `MotionClip` (`Engine/Animation/MotionClip.hpp`)**
   - `MotionClip{Name, Frames, Coordinates, Units, Capabilities}`.
   - `MotionFrame{TimestampSeconds, Joints[], optional<MotionRootSample> Root}`.
   - `MotionJointSample{Joint:SemanticRoleKey, optional<vec3> Position, optional<quat> Rotation, optional<float> Confidence}`.
   - `SemanticRoleKey = {Role:string, Laterality, optional<uint32 Index>}`. No representa topología cruda de 33 landmarks MediaPipe.
   - Validación (`MotionValidation.hpp`) exige timestamps finitos estrictamente crecientes, IDs válidos/no duplicados por frame, datos finitos.

3. **Correspondencias semánticas realizables sin inventar información**
   - Mapeo inequívoco confirmado contra `SemanticRole.hpp` (roles base: Pelvis,Spine,Neck,Head,Clavicle,Shoulder,Elbow,Wrist,Hip,Knee,Ankle):
     - left/right_shoulder -> Shoulder Left/Right
     - left/right_elbow -> Elbow Left/Right
     - left/right_wrist -> Wrist Left/Right
     - left/right_hip -> Hip Left/Right
     - left/right_knee -> Knee Left/Right
     - left/right_ankle -> Ankle Left/Right
   - **No mapeados automáticamente** (ambigüedad/inferencia): Nose/Eyes/Ears->Head, hips midpoint->Pelvis, Spine/Neck/Clavicle (no landmarks directos), manos/pies detalle. Se conservan los 33 landmarks crudos en NPZ.

4. **Formato de salida que conserva mejor los datos disponibles**
   - **NPZ (seleccionado, v1.0.0)**: conserva landmarks normalizados, world landmarks, visibility/presence, timestamps, detección por frame, metadatos, topología y mapping semántico sin pérdida.

5. **Información que no puede convertirse todavía a BVH/GLB sin inferencias adicionales**
   - No hay rotaciones articulares fiables, no hay jerarquía esquelética MediaPipe->rig, no hay bind pose, no hay convención ósea/retarget definida, no hay malla/skin. BVH/GLB requerirían inventar jerarquía, offsets, rotaciones y/o escala. **No implementados**.

### Decisiones

- NPZ como formato principal/verificable; BVH/GLB fuera de alcance.
- Separación de responsabilidades: CLI/args, extractor MediaPipe, esquema/mapping, NPZ writer, validación, tests.
- Escritura atómica (tmp+replace); ningún NPZ parcial válido en fallo.
- CPU por defecto; GPU opcional si el build MediaPipe lo soporta.
- Timestamps derivados `frame_index / source_fps`; `ts_ms=int(timestamp_seconds*1000)` para MediaPipe VIDEO mode (estrategia documentada).
- No se modificó `MotionClip` ni MotionIO: NPZ es formato intermedio externo; la conversión a MotionClip queda para adapter futuro sobre subset mapeado.

## B. Archivos creados y modificados

### Creados
- `Tools/MotionExtract/pyproject.toml`
- `Tools/MotionExtract/README.md`
- `Tools/MotionExtract/.gitignore`
- `Tools/MotionExtract/motion_extract/__init__.py`
- `Tools/MotionExtract/motion_extract/__main__.py`
- `Tools/MotionExtract/motion_extract/cli.py`
- `Tools/MotionExtract/motion_extract/extractor.py`
- `Tools/MotionExtract/motion_extract/schema.py`
- `Tools/MotionExtract/motion_extract/npz_io.py`
- `Tools/MotionExtract/motion_extract/validate.py`
- `Tools/MotionExtract/tests/test_cli.py`
- `Tools/MotionExtract/tests/test_npz_schema.py`
- `Docs/Diagnostics/08-140/Implementation_Report.md`
- `Docs/Diagnostics/08-140/run_full_cpu.txt`
- `Docs/Diagnostics/08-140/run_summary.json`

### Modificados
- Ninguno en `Engine/`, `App/`, `Tests/CMake`, CMake del motor, Animation, Rig, MotionIO, roadmap, o resultados 08-139.

## C. Instalación y dependencias

### Entorno (aislado, reproducible)
- Python 3.12 venv: `py -3.12 -m venv .venv` (ejemplo Windows CMD en `Tools/MotionExtract/README.md`).
- Instalación: `python -m pip install -e .` / dev: `python -m pip install -e .[dev]`.
- No dependencias globales, no MSYS2 UCRT64, no CMake.

### Dependencias (pyproject)
- `mediapipe==1.2.3` (validado 08-139)
- `numpy>=1.26,<3`
- `opencv-python-headless>=4.10,<5`
- dev: `pytest>=8.0`

### Modelo MediaPipe
- Descarga automática a `%LOCALAPPDATA%\koma-motion-extract\models\` si no existe; también `--model-path` para archivo local.
- URLs oficiales MediaPipe Pose Landmarker float16/latest documentadas en README/schema. No se incluyen pesos en repo.

## D. Ejecución CLI real

Comando ejecutado (desde raíz repo, venv aislado temp, modelo 08-139 cache reutilizado por ruta explícita):

```cmd
python -m motion_extract --input Docs/Diagnostics/08-139/reference/pexels_4767084_jumping_jacks.mp4 --output <temp-excluded>/jumping_jacks_full.npz --model full --model-path C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\models\mediapipe\pose_landmarker_full.task --device cpu
```

Resultado:
- frames_processed: **194**
- frames_detected: **194**
- frames_without_detection: **0**
- init_seconds: 0.3132
- inference_seconds: 28.3666
- total_seconds: 29.3264
- effective_fps: 6.8390
- NPZ validado: **0 errores** (`validate_npz_file`)

Salida generada en directorio temporal excluido del repo (no sobrescribe 08-139). Log: `Docs/Diagnostics/08-140/run_full_cpu.txt`. Resumen: `Docs/Diagnostics/08-140/run_summary.json`.

## E. Esquema y muestra NPZ

Schema: `koma.motionextract.mediapipe_pose@1.0.0`

### Arrays (verificado)
- `frame_index` (194,) int64
- `timestamp_seconds` (194,) float64, estrictamente creciente, `idx/source_fps`
- `detected` (194,) bool
- `landmarks_normalized` (194,33,3) float32
- `world_landmarks` (194,33,3) float32
- `visibility` (194,33) float32
- `presence` (194,33) float32

### Metadata (verificado)
- backend `mediapipe.tasks.vision.PoseLandmarker@1.2.3`, model `full`
- source fps 29.97002997002997, 3840x2160, 194 frames, duration 6.473133...
- convenciones normalizadas/world documentadas; world_units=`meters`; spatial ref `mediapipe_pose_world_hips_midpoint`
- `landmark_names` 33 canónicos; `semantic_mapping_json` con 12 mappings inequívocos.

### Muestra (estructura)
`landmarks_normalized[0,0] = [x,y,z]` normalizado imagen; `world_landmarks[0,0]` en metros estimados MediaPipe; `visibility/presence` [0,1]. Frames sin detección: NaN en coords, 0 scores, detected=false (probado en unit test).

## F. Pruebas de la herramienta

Ejecutadas en venv aislado temp, `Tools/MotionExtract`, `python -m pytest -q`:

- **13 passed, 0 failed**.

Cobertura:
- Validación args parser/defaults.
- Rechazo input inexistente, extensión input no soportada, extensión output no soportada.
- Rechazo extensión no .npz en writer.
- Validación esquema NPZ, shapes/dtypes, keys.
- Coherencia frames/detected counts.
- Timestamps finitos y estrictamente crecientes.
- Manejo frames sin detección (NaN coords, detected false, counts).
- Conservación landmarks/scores.
- Lectura independiente con `numpy.load(allow_pickle=False)`.

Integración real MediaPipe: ejecución CLI sobre vídeo 08-139, NPZ validado, 194/194.

## G. Compilación y aislamiento del motor

- **Sin dependencias Python en CMake/Engine**: no se modificó ningún CMake ni código C++.
- **Build Debug**: `cmake --build --preset windows-debug -j 8` -> `ninja: no work to do`.
- **CTest Debug**: 8/8 pass.
- **Build Release**: `cmake --build --preset windows-release -j 8` -> `ninja: no work to do`.
- **CTest Release**: 8/8 pass.
- **Aislamiento confirmado**: KomaEngine compila/testea sin Python/venv activo; herramienta vive en `Tools/MotionExtract` con pyproject propio.

## H. Limitaciones

- Solo NPZ; sin BVH/GLB (requerirían rotaciones/hierarquía/bind pose no disponibles).
- Sin retargeting, IK, reconstrucción rotaciones, animación skeleton motor, GUI.
- Sin adapter real MotionIO->MotionClip (solo mapping semántico documentado en NPZ).
- GPU depende del build MediaPipe; default CPU.
- Determinismo de inferencia no garantizado byte-a-byte por backend; se valida estructura/coherencia.
- No se incluyen pesos/modelos en repo.
- `MotionClip` actual no representa 33 landmarks crudos sin mapeo lossy; NPZ preserva datos completos.

## I. Estado final

**COMPLETADA**

Criterios cumplidos: CLI funcional en `Tools/MotionExtract`; vídeo 08-139 produce NPZ válido con comando documentado; NPZ contiene landmarks 3D, timestamps, puntuaciones y metadatos; esquema/limitaciones/coordenadas documentados; pruebas herramienta pasan (13/13); KomaEngine compila sin Python; Debug/Release + CTest pasan (8/8); instalación reproducible desde cero documentada.

**Sin commits.**
