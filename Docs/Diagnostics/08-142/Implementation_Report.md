# 08-142 — Auditoría y cierre del adaptador NPZ

## Estado

**08-142 cumple su criterio de aceptación** dentro del alcance actual: el adaptador NPZ existente (`MotionNpzImport` + `NpzMotionSourceAdapter`) fue auditado, se añadieron pruebas faltantes de cobertura, y no se duplicó funcionalidad. No se modificó el formato NPZ de 08-140 ni el contrato de MotionClip.

## 1. Auditoría de implementación

### Componentes auditados
- `Engine/MotionIO/MotionNpzImport.hpp/.cpp`
- `Engine/MotionIO/NpzMotionSourceAdapter.hpp`
- `Engine/MotionIO/MotionIOTypes.hpp`
- `Engine/MotionIO/CMakeLists.txt`
- `Engine/Animation/MotionClip.hpp`
- `Engine/Animation/MotionValidation.hpp`
- `Tests/Pure/MotionIO/motion_extract_backend_test.cpp`
- `Docs/Diagnostics/08-141/Implementation_Report.md`
- NPZ real 08-141.1: `C:\Users\Diego\AppData\Local\Temp\koma_08141_real_e2e_run\pexels_4767084_jumping_jacks.motionextract.npz`

### Hallazgos

1. **Biblioteca ZIP**: minizip del sistema (MSYS2/ucrt64), detectado por `pkg_check_modules(MINIZIP QUIET minizip)`. CMake define `KOMA_MOTIONIO_HAS_MINIZIP=1` cuando está disponible. Si no hay minizip, el importador devuelve `MotionIOErrorCode::ImportFailed` con mensaje claro ("NPZ import requires minizip..."); no se finge lectura. ZLIB solo no basta para leer contenedor ZIP/NPZ con minizip API.
2. **Lectura/validación NPY**: parser NPY mínimo propio (v1/v2), valida magic `\x93NUMPY`, versión, header, `descr`, `fortran_order`, `shape`, rango de datos. Soporta dtypes usados por el esquema (`<f4,<f8,<i4,<i8,|b1,<U*`). No es lector NumPy general; suficiente y acotado al esquema.
3. **Claves NPZ**:
   - **Obligatorias para importación actual**: `schema_name`, `schema_version`, `landmark_names`, `frame_index`, `timestamp_seconds`, `detected`, `world_landmarks`, `visibility`, `presence`, `semantic_mapping_json`.
   - **Presentes en esquema 08-140 pero no obligatorias para el importador mínimo**: metadatos de origen/backend/modelo/fps/convenciones, `landmarks_normalized`, contadores, `extra_metadata_json`, etc. Se preservan en NPZ; el importador no los requiere para construir `MotionClip`.
4. **Mapping a `MotionJointId`**: `semantic_mapping_json` se parsea; cada entrada valida `landmark`, `role` (`SemanticRole`), `laterality` (`Left/Right/Center`), `index` opcional. Se rechazan roles/lateralidades inválidas y claves duplicadas. El landmark se resuelve contra `landmark_names`; se genera `SemanticRoleKey{Role,Lat,Index}`.
5. **Timestamps/FPS**: `timestamp_seconds` (float64) se copian por frame; se validan finitos y estrictamente crecientes. `frame_index` se valida estrictamente creciente. No se convierten intervalos variables a frecuencia constante. `MotionClip` no tiene campo FPS explícito; el FPS/intervalo se obtiene de timestamps (`dt = t[i]-t[i-1]`, `fps=1/dt` cuando aplique). No se añadió campo innecesario.
6. **Confianza**: `min(clamp(visibility,0,1), clamp(presence,0,1))` cuando ambos finitos. Regla conservadora explícita; no probabilidad física. Valores no finitos hacen que la confianza se omita para ese sample; la posición puede mantenerse si es finita. Valores fuera de rango se clampan antes del `min`.
7. **MotionCapabilities**: `HasTimestamps=true`, `HasJointPositions=true` si hay posiciones, `HasJointRotations=false`, `HasRootPosition=false`, `HasRootRotation=false`, `HasConfidence=true` si hay confianza, `HasCoordinateMetadata=true`, `HasUnitMetadata=true` con `Meters/1.0` (convención world de MediaPipe en metros). No se inventan rotaciones/root.

## 2. Funcionalidades ya cubiertas por 08-141

- Backend externo asíncrono y runner de proceso.
- Importador NPZ -> `MotionClip` con validación de esquema/shape/timestamps/mapping.
- `NpzMotionSourceAdapter`.
- Tests de NPZ válido, corrupto, schema/version incompatible, dims incorrectas, timestamps inválidos, scores fuera de rango, mapping duplicado, conversión sin rotaciones/root, frames sin detección, adapter, integración con proceso simulado y E2E real C++->MediaPipe->NPZ->MotionClip.
- Documentación 08-141.

## 3. Gaps encontrados y correcciones realizadas

- **Cobertura de pruebas insuficiente para cierre 08-142**: faltaban comprobaciones explícitas de número/nombres/roles de joints, valores de timestamps/FPS derivable, valor concreto de confianza, claves obligatorias faltantes con mensaje, mapping inválido por laterality, y verificación opcional del NPZ real 08-141.1.
- **Corrección**: se añadió `TestNpzAdapter08142` en `Tests/Pure/MotionIO/motion_extract_backend_test.cpp`. No se duplicó lógica de importación ni se creó un segundo adaptador.
- **Sin cambios de código de producción necesarios** para cumplir el criterio de 08-142 tras la auditoría.

## 4. Decisión sobre minizip/zlib

- **Decisión**: mantener **minizip** del sistema (MSYS2/ucrt64) como dependencia privada de `KomaEngineMotionIO` para leer NPZ (ZIP). `nlohmann_json` ya vendorizado se usa para `semantic_mapping_json`.
- **Justificación**: NPZ es un ZIP de `.npy`; minizip proporciona lectura ZIP directa y ya está disponible en el entorno. ZLIB solo no implementa la capa ZIP. No se añadió dependencia nueva al repo.
- **Comportamiento sin minizip**: compilación/config puede marcar `KOMA_MOTIONIO_HAS_MINIZIP=0`; el importador retorna error claro, sin crash ni lectura parcial.

## 5. Tratamiento de FPS, timestamps y confianza

- **Timestamps**: fuente de verdad por frame (`timestamp_seconds` float64). Se preservan tal cual; validación exige finitos y estrictamente crecientes. Intervalos variables no se normalizan.
- **FPS**: no se almacena campo FPS en `MotionClip`. Se deriva de timestamps cuando se necesita (`1/dt`). `source_fps` existe en NPZ como metadata de origen; el importador no lo usa para reescribir timestamps.
- **Confianza**: por joint sample, `confidence = min(clamp(visibility,0,1), clamp(presence,0,1))`. Si no finita, se omite. No se inventa confianza para frames no detectados (sin joints).

## 6. Capacidades declaradas

Para NPZ MediaPipe importado:
- `HasTimestamps = true`
- `HasJointPositions = true` (si hay samples con posición)
- `HasJointRotations = false`
- `HasRootPosition = false`
- `HasRootRotation = false`
- `HasConfidence = true` (si hay samples con confianza)
- `HasCoordinateMetadata = true` (metadata presente; ejes/handedness pueden quedar Unknown porque el NPZ no da ejes máquina-parseables inequívocos)
- `HasUnitMetadata = true` (`Meters`, `MetersPerUnit=1.0`)

## 7. Pruebas ejecutadas y resultados

- **Debug build**: `cmake --build build/debug --config Debug` — OK.
- **Debug CTest**: `ctest --test-dir build/debug --output-on-failure` — **9/9 PASS**.
- **Release build**: `cmake --build build/release --target KomaEngineMotionExtractBackendTests` / full Release build — OK.
- **Release CTest**: `ctest --test-dir build/release --output-on-failure` — **9/9 PASS**.
- **`KomaEngineMotionExtractBackendTests`** (incluye 08-141 + 08-142): **75 checks, 0 failed**.
- **E2E real 08-141.1**: ya validado previamente (PASS); el test 08-142 incluye comprobación opcional del NPZ real si el archivo temp existe.
- **MotionExtract pytest**: no ejecutado en esta pasada (no se modificó extractor/contrato NPZ).

## 8. Limitaciones restantes

- `MotionClip` no almacena FPS explícito ni convención de ejes parseada; se documenta derivación por timestamps y metadatos NPZ.
- Importador NPZ minimalista para esquema conocido; no lector NumPy/ZIP general.
- Rutas UTF-8 no ASCII pueden depender del build de minizip en Windows.
- Solo se importa subconjunto semántico mapeado (12 joints); 33 landmarks normalizados y topología completa permanecen en NPZ.
- Sin rotaciones/root/IK/retargeting/BVH/GLB.

## Conclusión

**08-142 cumple su criterio de aceptación.** El adaptador NPZ requerido existe, está integrado con MotionIO, importa NPZ del esquema MediaPipe elegido a `MotionClip` con timestamps/confianza/capacidades coherentes, y cuenta con pruebas automatizadas y validación Debug/Release verde. No se duplicó funcionalidad.
