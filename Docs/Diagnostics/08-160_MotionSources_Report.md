# 08-160 — Motion Sources (imported / procedural / manual)

**Fecha:** 2026-12-07  
**Tipo:** Implementación de fuentes semánticas (header-only, pure)  
**Estado:** completada (criterios de aceptación cumplidos)

## 1. Auditoría de integración

### Infraestructura 08-159 (reutilizada)
- `ISemanticMotionSource.hpp`: contrato `Evaluate(double absoluteTimeSeconds) const -> SemanticMotionSourceResult` (Pose, Error, Message, MissingRoles).
- `MobilityController.hpp`: registro por `shared_ptr<ISemanticMotionSource>`, peso/capa/enabled, evaluación común por tiempo absoluto, mezcla por capa (SLERP/LERP, normalización de pesos) y composición por capas (override ascendente). Sin conocimiento de tipos concretos.
- `ClipSemanticMotionSource`/`ConstantSemanticMotionSource`: fuentes mínimas de validación de 08-159 (no se asumieron como implementación completa de 08-160).

### Retargeting (reutilizado)
- `SemanticPoseRetargeter.hpp` (08-152): `BuildSemanticPoseFromLocalRotations(...)` convierte rotaciones locales fuente->delta SemanticPose (`QposeLocal = QreferenceLocal * Qdelta`), con compensación opcional de alineación.
- `PositionBasedRetargeter.hpp` (08-153): `BuildSemanticPoseFromPositions(...)` reconstruye orientación desde posiciones 3D (dirección + twist por plano de flexión cuando disponible; preserva twist si indeterminado).
- `BvhSemanticPoseRetarget.hpp`: helper BVH->SemanticPose (usa 08-152); no se duplicó.

### MotionClip
- `Animation::MotionClip`: frames con `TimestampSeconds`, joint samples (`SemanticRoleKey`, posición/rotación/confianza opcionales), root opcional, capabilities/metadata.
- La evaluación por tiempo absoluto se realiza por muestreo entre frames (clamp a rango) con interpolación SLERP/LERP; timestamps irregulares soportados.

## 2. Arquitectura final
- `ImportedMotionSource` (`Engine/Animation/ImportedMotionSource.hpp`): `ISemanticMotionSource` sobre `MotionClip` + config explícita de retargeting.
- `ProceduralMotionSource` (`Engine/Animation/ProceduralMotionSource.hpp`): `ISemanticMotionSource` procedural parametrizable (caso obligatorio: oscilación de codo).
- `ManualMotionSource` (`Engine/Animation/ManualMotionSource.hpp`): `ISemanticMotionSource` con API explícita por roles semánticos.

Ninguna fuente acoplada a GL/Scene/Renderer/Model/ECS. Sin índices de hueso.

## 3. Fuente importada (retargeting reutilizado)

### Caminos
- **Rotation** (`ImportedMotionPath::Rotation`): muestrea rotación local por rol en frames y llama a `BuildSemanticPoseFromLocalRotations` (08-152). Requiere `TargetReferenceLocalRotationsByRole`; `SourceReferenceLocalRotationsByRole` opcional (default identidad). Alineación opcional por rol.
- **Position** (`ImportedMotionPath::Position`): muestrea posiciones de rol/hijo/(secundario) y llama a `BuildSemanticPoseFromPositions` (08-153). Requiere `PositionRoles` con referencias/rotaciones de referencia explícitas.

### Selección de camino (sin ambigüedad)
- El camino se selecciona explícitamente por `ImportedMotionSourceConfig::Path`. No se mezclan caminos automáticamente cuando hay ambos datos.

### Comportamiento
- Tiempo absoluto, clamp fuera de rango, soporte de timestamps irregulares (búsqueda de intervalo).
- No modifica el `MotionClip` original.
- Roles sin datos/referencia/config => reportados en `MissingRoles`; no se inventan datos.
- Proxy/derived: no se generan como observados en el camino de rotación (solo muestras de joints presentes en frames). 

## 4. Fuente procedural

`ProceduralOscillationConfig`: `Role`, `AmplitudeRadians`, `FrequencyHz`, `PhaseRadians`, `AxisLocal`, `Enabled`.

Fórmula:
`angle(t) = AmplitudeRadians * sin(2*pi*FrequencyHz*t + PhaseRadians)`
`delta = normalize(angleAxis(angle, normalize(AxisLocal)))`

- Evaluación por tiempo absoluto, determinista.
- Sin acumulación por DeltaTime.
- Validación: rol válido, parámetros finitos, frecuencia >= 0, eje no nulo.
- `Enabled=false`: devuelve pose vacía (sin contribución), sin error.

## 5. Integración procedural con MobilityController
- Registrada como `ISemanticMotionSource` (`std::make_shared<ProceduralMotionSource>`) sin modificar `MobilityController`.
- Pruebas: evaluación por controlador, cambio de codo visible, solo rol afectado, reproducible, desactivación elimina contribución, convivencia con otra fuente en misma capa (mezcla 50/50).

## 6. Fuente manual (API)

`ManualMotionSource`:
- `SetRoleRotation(key, localDelta, error)` — valida key/quat, normaliza, almacena.
- `GetRoleRotation(key)` — consulta.
- `ResetRole(key, error)` — elimina rol.
- `HasRole(key)` — disponibilidad.
- `Evaluate(absoluteTimeSeconds)` — copia determinista de la pose (tiempo validado; no altera estado).
- `Clear()/GetPose()` utilitarios.

Errores explícitos para key inválida, quat inválido, reset de rol inexistente.

### Ejemplo (codo)
```cpp
ManualMotionSource src("manual");
src.SetRoleRotation(RK("Elbow", Laterality::Left), glm::angleAxis(glm::radians(25.f), glm::vec3(1,0,0)));
auto pose = src.Evaluate(0.0).Pose; // contiene Elbow Left = 25deg
```

## 7. Determinismo y aislamiento
- Mismo tiempo + mismo estado => mismo resultado en las 3 fuentes.
- Sin DeltaTime acumulado.
- Imported no muta `MotionClip`; Manual devuelve copia; Procedural es puro por evaluación.
- Resultados mutados por el caller no afectan fuentes.
- Sin estado mutable compartido entre instancias.

## 8. Pruebas y resultados

### Suites nuevas
- `KomaEngineMotionSourcesTests` (Debug): **58/58 PASS**.
- `KomaEngineMotionSourcesTests` (Release): **58/58 PASS**.

Cobertura: rotación importada (08-152), posición importada (08-153), clamp temporal, determinismo, clip intacto; procedural (amplitud/frecuencia/fase/eje/disable/invalid/determinismo); integración MobilityController (registro, evaluación, disable, mezcla); manual (set/get/reset/has/eval/invalid); aislamiento.

### Build
- Debug full: OK (`windows-debug`).
- Release full: OK (`windows-release`).

### CTest
- Debug: 26/27 PASS en pasada inicial; único fallo `KomaEngineRigSerializationTests` (flaky, preexistente). Reejecución aislada: **1/1 PASS**.
- Release: **27/27 PASS**.

## 9. Archivos creados/modificados

### Creados
- `Engine/Animation/ImportedMotionSource.hpp`
- `Engine/Animation/ProceduralMotionSource.hpp`
- `Engine/Animation/ManualMotionSource.hpp`
- `Tests/Pure/Animation/motion_sources_test.cpp`
- `Docs/Diagnostics/08-160_MotionSources_Report.md`

### Modificados
- `Tests/CMakeLists.txt` (registro `KomaEngineMotionSourcesTests`)

## 10. Limitaciones
- ImportedMotionSource requiere configuración explícita de referencias (no auto-resuelve skeleton/ReferencePose).
- Modo posición requiere configuración de cadena por rol (rol/hijo/secundario y referencias).
- No hay editor UI ni importación de archivos nuevos; no hay blending avanzado/máscaras.
- `KomaEngineRigSerializationTests` mostró flake intermitente en Debug (pasa aislado); no relacionado.

## Cierre
Se cumplen los criterios de 08-160: fuente importada produce `SemanticPose` vía retargeting existente (08-152/08-153), fuente procedural produce pose reproducible y funciona vía `MobilityController`, fuente manual permite modificar codo por API; las tres respetan `ISemanticMotionSource`; pruebas muestran determinismo/aislamiento y no regresiones relevantes.
