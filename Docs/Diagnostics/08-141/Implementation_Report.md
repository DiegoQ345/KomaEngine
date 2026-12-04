# 08-141 — Lanzador opcional del backend desde el motor

## Estado

**Implementado y validado técnicamente (Debug/Release + CTest + pytest herramienta).** No se declara integración GUI/editor ni flujo de producto final; la tarea queda en el alcance pedido: backend externo opcional, job asíncrono, importador NPZ->MotionClip, adapter MotionIO, tests y documentación.

## Auditoría (previa a cambios)

- MotionIO 08-138: `IMotionExtractionBackend`, `IMotionSourceAdapter`, `MotionAdapterRegistry`, `MotionIOResult/Status/Error`, dummies y test `KomaEngineMotionIOTests` existen y siguen pasando.
- Animation 08-137: `MotionClip`/`MotionCapabilities`/`MotionValidation` canónicos; `MotionJointId = Rig::SemanticRoleKey`.
- Rig: `SemanticRoleKey`/`SemanticRole`/`Laterality` en `Engine/Rig/SemanticRole.hpp`.
- Herramienta 08-140: `Tools/MotionExtract` CLI Python/MediaPipe genera NPZ `koma.motionextract.mediapipe_pose@1.0.0` con 33 landmarks, world landmarks, visibility/presence, timestamps y mapping semántico explícito de 12 joints.
- No existía backend de proceso externo, ni importador NPZ C++, ni job asíncrono en MotionIO.

## Diseño implementado

### Contrato asíncrono
- `Engine/MotionIO/MotionExtractionJob.hpp`: job pollable/no bloqueante con `GetStatus`, `GetProgress`, `GetDiagnostics`, `GetResult`, `Cancel`, `Poll`. Estados terminales: `Succeeded/Failed/Cancelled/TimedOut`.
- `IMotionExtractionBackend` extendido con `Start(...)` por defecto compatible (`CompletedMotionExtractionJob` envuelve `Extract()` síncrono) para no romper backends existentes.

### Backend externo
- `Engine/MotionIO/ExternalProcessMotionExtractionBackend.*`: configura Python executable, `ToolRoot`, módulo, modelo, device, timeout y args extra controlados. No usa shell; lanza proceso con argv (`CreateProcessW`).
- Validación previa: config, existencia de python/toolroot/video, extensión soportada.
- Salida NPZ: `<output-dir>/<stem>.motionextract.npz` (o directorio del vídeo por defecto). Limpia salida previa/parcial en fallo/cancel/timeout/salida inválida.
- Progreso: consume JSONL por stdout (`--progress-format jsonl` añadido a MotionExtract). stderr se captura como diagnóstico.
- Timeout: termina proceso, marca `TimedOut`, limpia parcial. Cancelación: idempotente, termina proceso, marca `Cancelled`, limpia parcial.

### Importación NPZ -> MotionClip
- `Engine/MotionIO/MotionNpzImport.*`: lee NPZ (ZIP de `.npy`) con minizip; parser NPY mínimo para dtypes/shapes usados; valida schema/version, arrays requeridos, shapes, dtypes, timestamps estrictamente crecientes, frame_index creciente, mapping semántico válido/sin duplicados.
- Conversión: solo 12 joints mapeados semánticamente (`Shoulder/Elbow/Wrist/Hip/Knee/Ankle`, L/R). `HasJointPositions/HasTimestamps/HasConfidence/HasUnitMetadata/HasCoordinateMetadata=true`; rotaciones/root ausentes (`false`) y no inventadas.
- Confianza: `min(clamp(visibility,0,1), clamp(presence,0,1))`; regla conservadora explícita, no probabilidad física.
- Frames sin detección: frame conservado con timestamp, sin joint samples inventados.
- Warnings: pérdida de información (33 landmarks normalizados/topología completa/vis-pres originales no representados en MotionClip) y ausencia de rotaciones/root.

### Adapter MotionIO
- `Engine/MotionIO/NpzMotionSourceAdapter.hpp`: `IMotionSourceAdapter` para NPZ MotionExtract; produce `MotionClip` validado.

### Configuración
- `ExternalProcessMotionBackendConfig::FromEnvironment()`: `KOMA_MOTIONEXTRACT_PYTHON`, `KOMA_MOTIONEXTRACT_TOOL_ROOT`, `KOMA_MOTIONEXTRACT_MODEL`, `KOMA_MOTIONEXTRACT_DEVICE`, `KOMA_MOTIONEXTRACT_TIMEOUT_MS`. Si no configurado/inexistente, error claro; motor puede seguir sin extractor.

## Archivos tocados/creados

- `Engine/MotionIO/CMakeLists.txt` (STATIC lib, minizip/zlib/nlohmann_json, sin Python/MediaPipe)
- `Engine/MotionIO/MotionIOTypes.hpp` (error/status/progress structs)
- `Engine/MotionIO/MotionExtractionJob.hpp` (nuevo)
- `Engine/MotionIO/IMotionExtractionBackend.hpp` (Start async, compat)
- `Engine/MotionIO/ExternalProcessMotionExtractionBackend.hpp/.cpp` (nuevo)
- `Engine/MotionIO/ProcessRunner.hpp/.cpp` (nuevo, Win32 CreateProcessW, sin shell)
- `Engine/MotionIO/MotionNpzImport.hpp/.cpp` (nuevo)
- `Engine/MotionIO/NpzMotionSourceAdapter.hpp` (nuevo)
- `Engine/CMakeLists.txt` (ya incluía Animation/MotionIO; sin cambios funcionales nuevos en esta pasada)
- `Tests/CMakeLists.txt` (añade helper + `KomaEngineMotionExtractBackendTests`)
- `Tests/Pure/MotionIO/motion_extract_backend_test.cpp` (nuevo)
- `Tests/Pure/MotionIO/motion_extract_test_helper.cpp` (nuevo)
- `Tools/MotionExtract/motion_extract/cli.py` (`--progress-format jsonl`)
- `Tools/MotionExtract/motion_extract/extractor.py` (`progress_callback` estructurado)
- `Tools/MotionExtract/README.md` (documenta JSONL)

## Validación ejecutada

- Debug build: `cmake --build build/debug --config Debug` — OK.
- Debug CTest: `ctest --test-dir build/debug --output-on-failure` — **9/9 PASS**.
- Release build: `cmake --build build/release --config Release` — OK.
- Release CTest: `ctest --test-dir build/release --output-on-failure` — **9/9 PASS**.
- MotionExtract pytest (venv 08-140): `python -m pytest Tools/MotionExtract/tests -q` — **13/13 PASS**.

## Tests 08-141 añadidos

- NPZ import: válido, inexistente, corrupto, schema/version incompatible, shape incorrecta, timestamps inválidos, scores fuera de rango (clamped/conservador), mapping duplicado.
- Conversión NPZ->MotionClip: timestamps/posiciones/confianza, sin rotaciones/root inventadas, 12 joints por frame detectado, frames sin detección válidos, `MotionValidation` OK, `NpzMotionSourceAdapter`.
- Backend proceso externo (helper simulado): ejecutable inexistente, tool root inexistente, fallo con exit code + stderr capturado, timeout, captura stderr/progreso, paths con espacios Windows, salida NPZ válida -> import a MotionClip, salida inválida, cancelación.

## Limitaciones / riesgos

- El importador NPZ usa minizip; rutas UTF-8 no ASCII pueden depender del build de minizip en Windows. Tests usan paths temporales ASCII.
- Parser NPY mínimo deliberado para el esquema conocido; no es un lector NumPy general.
- No hay servicio de alto nivel del motor/UI/editor para lanzar extracciones; la integración es por API MotionIO.
- No se ha ejecutado extracción real MediaPipe end-to-end desde C++ en este cierre (requiere venv/modelo); la integración real está cubierta por contrato/proceso simulado y por la herramienta Python validada en 08-140. Ejecutable/config ausente debe dar error claro (probado).
- La conversión importa solo el subconjunto semántico mapeado; landmarks normalizados y 33-landmark topology se preservan en NPZ, no en MotionClip.

## No hecho (fuera de alcance)

- No GUI/editor, no retargeting, no IK, no BVH/GLB, no generar rotaciones/root inventadas, no deps Python/MediaPipe en CMake del motor, no copiar NPZ grandes al repo salvo los diagnósticos pequeños ya existentes.


## 08-141.1 — Validación end-to-end real

### A. Integración real
- **Ejecutable de diagnóstico**: `Tests/Pure/MotionIO/motion_extract_real_e2e.cpp` (target `KomaEngineMotionExtractRealE2E`, no registrado como CTest por defecto; requiere entorno real).
- **Flujo validado**: `ExternalProcessMotionExtractionBackend -> Python/MediaPipe (MotionExtract) -> NPZ -> MotionNpzImport -> MotionClip -> MotionValidation`.
- **Config real usada**:
  - Python: `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08140\venvs\motionextract\Scripts\python.exe`
  - ToolRoot: `G:\Repositorios\KomaEngine\Tools\MotionExtract`
  - Modelo: `full` + `--model-path C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\models\mediapipe\pose_landmarker_full.task`
  - Device: `cpu`
  - Vídeo: `Docs/Diagnostics/08-139/reference/pexels_4767084_jumping_jacks.mp4`
  - Salida: directorio temporal nuevo/exclusivo `C:\Users\Diego\AppData\Local\Temp\koma_08141_real_e2e_run` (limpiado antes de ejecutar); NPZ generado: `...\pexels_4767084_jumping_jacks.motionextract.npz`.
- **Resultado**: `RESULT=PASS`. `final_status=Succeeded`, `progress_events=569`, `total_seconds=35.7839`, `frames=194`, `frames_with_joints=194`, `joints_per_frame_min=12`, `joints_per_frame_max=12`, `has_expected_semantic_roles=1`, `any_rotation=0`, `any_root=0`, `saw_progress=1`, `warnings=3`, `diagnostics_count=53`. Stderr de MediaPipe/LiteRT capturado como diagnóstico.
- **Comprobaciones**: no se reutilizó NPZ anterior (salida en dir temporal fresco); timestamps estrictamente crecientes; roles semánticos esperados (Shoulder/Elbow/Wrist/Hip/Knee/Ankle L/R); sin rotaciones/root; MotionClip válido por `MotionValidation`.

### B. Progreso y errores
- Se recibieron eventos JSONL reales (`start`, `model_init`, `processing`, `complete`).
- Progreso coherente hasta `194/194`, `100%`.
- No se marcó éxito antes de terminar y validar/importar NPZ; el backend comprueba existencia/lectura NPZ antes de `Succeeded`.
- Fallo de proceso no se presenta como éxito (cubierto por tests simulados previos y contrato del backend).

### C. Robustez del proceso
- **Fix aplicado**: `ProcessRunner::Join()` pasó de espera indefinida a `bool Join(uint32_t timeoutMs = 5000)` acotado. Tras `TerminateProcess`, espera limitada; evita bloqueo indefinido.
- El backend no usa hilos de lectura dedicados; usa `PeekNamedPipe/ReadFile` no bloqueantes en `Poll()`, por lo que no hay join de hilos de lectura. stdout/stderr se drenan en cierre/poll.
- Timeout/cancelación/terminación/limpieza parcial cubiertos por tests simulados; E2E real cubre camino feliz.

### D. Aislamiento de plataforma
- `ProcessRunner.hpp` no incluye Win32; la implementación Win32 está aislada en `ProcessRunner.cpp` bajo `#ifdef _WIN32`. No se filtran APIs Win32 a Animation/Core/Rig.
- **Limitación actual**: implementación de proceso solo Windows (`_WIN32`); stub no-Windows retorna error controlado. No se declara portabilidad completa del backend externo; se documenta soporte Windows actual.

### E. Pruebas
- `KomaEngineMotionExtractBackendTests` (simulado, Debug/Release): PASS.
- `KomaEngineMotionIOTests`: PASS.
- `KomaEngineMotionExtractRealE2E` (real, manual/diagnóstico): PASS con config indicada.
- `Tools/MotionExtract` pytest: 13/13 PASS.

### F. Build y CTest
- Debug build: OK. Debug CTest: **9/9 PASS**.
- Release build: OK. Release CTest: **9/9 PASS**.

### G. Limitaciones
- E2E real depende de venv/modelo local; no se registra como CTest por defecto.
- Rutas UTF-8 no ASCII pueden depender del build de minizip (limitación conocida).
- Backend externo soportado en Windows por ahora; no se promete portabilidad.
- Conversión importa solo subconjunto semántico mapeado; sin rotaciones/root.

### H. Estado final
**08-141.1 validado técnicamente en el entorno disponible**: integración real C++->MotionExtract/MediaPipe->NPZ->MotionClip ejecutada y PASS, con Debug/Release CTest verdes. No commit.
