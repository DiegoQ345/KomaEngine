# 08-159 — Mobility Layer (fuentes semánticas y mezcla)

**Fecha:** 2026-12-07  
**Tipo:** Implementación de infraestructura (header-only, pure)  
**Estado:** completada (criterios de aceptación cumplidos)

## 1. Auditoría inicial

### SemanticPose (`Engine/Animation/SemanticPose.hpp`)
- Pose por `SemanticRoleKey` (rol + lateralidad + índice opcional), sin índices de hueso.
- Rotaciones como deltas locales: `QposeLocal = QreferenceLocal * Qdelta`.
- Soporta root position/rotation y body scale opcional.
- API existente: `Set/Get/Has/RemoveRotation`, root/scale, `Validate()`, `InterpolateSemanticPose` (SLERP rot/root, LERP pos/scale, preserva roles ausentes con issues), `CompareSemanticPose`.

### Fuentes/sistemas existentes revisados
- `Engine/Animation/MotionClip.hpp`: clip semántico (frames con timestamp, joint samples por `SemanticRoleKey`, root opcional, metadata/capabilities). Reutilizado por la fuente de clip de prueba.
- `Engine/Animation/SemanticPoseRetargeter.hpp` / `PositionBasedRetargeter.hpp`: retargeting a `SemanticPose` (no son fuentes time-based; no duplicados).
- `Engine/MotionIO/IMotionSourceAdapter.hpp`: adapta fuente almacenada -> `MotionClip` (IO/offline). Concepto distinto a fuente semántica evaluable por tiempo; no duplicado.
- `Engine/Animation/AnimationBlender.hpp`: blend de `EvaluatedAnimationTrack` (sistema node-index legacy), no `SemanticPose`. No reutilizable para esta capa.

No se encontró `MobilityController` ni `ISemanticMotionSource` existente.

## 2. Arquitectura implementada
- `ISemanticMotionSource` (interfaz): evalúa tiempo absoluto -> `SemanticMotionSourceResult` (SemanticPose + error + missing roles).
- `MobilityController`: registra fuentes por nombre (shared_ptr a interfaz), peso, capa, enabled; evalúa todas al mismo tiempo; mezcla por capa y compone capas.
- Fuentes mínimas de validación (08-159): `ConstantSemanticMotionSource`, `ClipSemanticMotionSource` (usa `Animation::MotionClip` existente). No son las fuentes concretas de 08-160.

No acoplado a GL/Renderer/Scene/Model/ECS. No usa índices de hueso.

## 3. Contrato `ISemanticMotionSource`
- `GetSourceId()` estable para diagnóstico.
- `Evaluate(double absoluteTimeSeconds) const`.
- Determinista para mismo estado+tiempo.
- No usa DeltaTime acumulado.
- No modifica datos de fuente ni pose de referencia.
- Retorna `Ok/Error` explícito (`InvalidTime`, `InvalidSource`, `EvaluationFailed`) y `MissingRoles`.

## 4. Responsabilidades de `MobilityController`
- Registro/eliminación de fuentes (`AddSource/RemoveSource`).
- Configuración por fuente: peso, capa, enabled (`SetWeight/SetLayer/SetEnabled`).
- Evaluación conjunta al mismo instante (`Evaluate`).
- Mezcla de poses semánticas y composición por capas.
- Diagnósticos por fuente/capa (errores no corrompen el controlador; fuentes válidas pueden seguir contribuyendo).
- No conoce tipos concretos de fuentes (solo interfaz).

## 5. Reglas de pesos y mezcla
- Peso finito >= 0. `weight == 0` no contribuye. Peso negativo/NaN/Inf: rechazado en configuración y error si aparece en evaluación.
- Pesos normalizados por suma de pesos participantes dentro de la capa.
- Todas desactivadas / todos cero: sin contribución de capa (diagnosticado, sin NaN).
- Rotaciones: SLERP (glm::slerp) acumulativa con pesos normalizados; camino corto (`dot<0` flip); normalización de quaternions.
- Posición root: LERP ponderada. Rotación root: SLERP ponderada. BodyScale: LERP ponderada.
- Roles ausentes: no se inventan como identidad; se mezclan solo entre fuentes que proveen el rol (re-normalización entre proveedores). Roles faltantes reportados por fuente (`MissingRoles`/diagnóstico).
- No hay mezcla aritmética de componentes de quaternion.

## 6. Reglas de composición por capas
- **Misma capa:** mezcla ponderada de fuentes (blend) => una pose de capa.
- **Capas diferentes:** evaluación en orden ascendente de id de capa (determinista), luego composición por override (la capa posterior reemplaza roles/root/scale presentes). Simple y documentado; sin máscaras por hueso/prioridades avanzadas.

## 7. Resultado de mezcla 50/50 (aceptación)
- Fuente A: `ClipSemanticMotionSource` sobre `Animation::MotionClip` (frame t=0: elbow identity, root x=0).
- Fuente B: `ConstantSemanticMotionSource` (elbow 90° alrededor de Z, root x=10).
- Misma capa, pesos 0.5/0.5, evaluado en `t=0.0`.
- Resultado: elbow ~45° (tolerancia test 0.5°), root.x = 5.0. Determinista (re-evaluación idéntica).

## 8. Extensibilidad
- Se registró una tercera fuente (`OffsetConstantSource`, definida en el test) implementando `ISemanticMotionSource` y se evaluó sin modificar `MobilityController`.
- Añadir fuentes nuevas requiere implementar la interfaz y registrarlas.

## 9. Build / tests

### Build
- Debug configure/build: OK (`windows-debug`, objetivo `KomaEngineMobilityLayerTests`).
- Release configure/build: OK (`windows-release`, objetivo `KomaEngineMobilityLayerTests`).

### Suite nueva
- `KomaEngineMobilityLayerTests` Debug: **40/40 PASS**.
- `KomaEngineMobilityLayerTests` Release: **40/40 PASS**.

### CTest
- Debug: **26/26 PASS** (`ctest --test-dir build/debug --output-on-failure`).
- Release: **26/26 PASS** (`ctest --test-dir build/release --output-on-failure`).

Incluye regresiones existentes (Animation, MotionIO, retargeting, Rig Serialization) dentro de CTest.

## 10. Archivos creados/modificados

### Creados
- `Engine/Animation/ISemanticMotionSource.hpp`
- `Engine/Animation/MobilityController.hpp`
- `Engine/Animation/ConstantSemanticMotionSource.hpp`
- `Engine/Animation/ClipSemanticMotionSource.hpp`
- `Tests/Pure/Animation/mobility_layer_test.cpp`
- `Docs/Diagnostics/08-159_MobilityLayer_Report.md`

### Modificados
- `Tests/CMakeLists.txt` (registro de `KomaEngineMobilityLayerTests`).

## 11. Limitaciones
- `ClipSemanticMotionSource` mapea `MotionJointSample.Rotation` directamente a delta local de `SemanticPose` (convención explícita, fixture/controlado); no ejecuta retargeting.
- Composición entre capas es override determinista (no máscaras por hueso ni blend avanzado).
- No hay fuentes concretas de 08-160 (importado/procedural/manual real) ni integración con runtime/App.
- Sin cambios de roadmap/commits.

## Cierre
Todos los criterios de aceptación de 08-159 se cumplen: dos fuentes (clip importado de prueba + constante) se mezclan al 50% con resultado esperado; añadir una fuente nueva no requirió modificar `MobilityController`.
