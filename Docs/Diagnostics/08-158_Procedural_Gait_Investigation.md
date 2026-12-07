# 08-158 — Auditoría de locomoción procedural y conservación de proporciones

**Fecha:** 2026-12-07  
**Tipo:** Investigación estática (sin cambios de código, sin ejecución de App)  
**Alcance:** demo Leg IK procedural (`KOMA_LEG_IK_DEMO`) y sistemas de soporte (`LegIK`, `TwoBoneIKSolver`, `SemanticPose`, `SemanticConstraints`).

## 1. Resumen ejecutivo

- **No se encontró evidencia de cambio real de escala del pie en la demo auditada.** La demo no renderiza geometría de pie (mesh) ni aplica transformaciones de escala: representa la pierna con líneas debug y marcadores de tamaño fijo.
- **Lo que puede percibirse como "pie más pequeño" no está confirmado por escala.** Hipótesis compatibles con la evidencia estática: foreshortening/perspectiva, representación mínima (solo tobillo/planta como marcador), y cambio de configuración de la pierna durante swing. No se puede confirmar la percepción visual sin validación visual/manual instrumentada.
- **La pelvis está efectivamente fija en su trayectoria base.** La demo define `hipCenter` con altura constante (`0.95`) y avance lineal en X; solo aplica `PelvisDeltaY` calculado por `SolveTwoLegGroundIK` (corrección vertical común). No hay sway lateral, oscilación vertical periódica ni rotación de pelvis.
- **La cadena en swing no usa IK de dos huesos en la implementación actual.** `LIK_SolveOneLeg` retorna temprano cuando `Supported == false` ("Swing (no contact constraint)") y no llama a `SolveTwoBoneIK`; usa las posiciones de entrada (con `PelvisDeltaY`). La flexión de rodilla en swing depende de la posición de rodilla "guess" procedural, no de una solución IK de contacto/swing.
- **Las longitudes de segmentos sí se preservan cuando se ejecuta `TwoBoneIKSolver` (stance).** El solver reconstruye el punto medio con `L1/L2` derivados de las posiciones de entrada. En swing, al no resolverse IK, no hay garantía equivalente más allá de la construcción procedural de los puntos.

## 2. Reconstrucción de la representación del pie (demo)

**Archivo/funciones:** `Engine/Core/Application.cpp`, bloque `// 08-158 LegIK visual validation demo` (setup ~L1043-1056, control ~L1356-1364, render ~L1621-1896).

### Qué se dibuja
- `DebugLineRenderer legIkDemoLines` (líneas debug). No hay mesh de pie.
- `addMarker(p,s,c)`: dibuja 3 líneas cruzadas (ejes X/Y/Z) con tamaño fijo `s` alrededor de `p`. No aplica escala de objeto, matriz de modelo ni transform jerárquica.
- `drawLeg(...)` dibuja:
  - línea cadera->rodilla y rodilla->tobillo (`SolvedHipPos -> SolvedKneePos -> SolvedAnklePos`).
  - marcadores: cadera `s=0.03`, rodilla `0.03`, tobillo `0.03` (color por estado), target `0.025`, punto de suelo `0.02`.
  - línea naranja desde punto de suelo (`gpt`) al tobillo resuelto.
- El suelo/plano y escalón se dibujan con líneas/box (`addBox`), tamaño fijo.

### Posición/orientación del pie
- No existe "pie" como entidad rígida separada: la representación efectiva es el **tobillo/planta** como punto (`SolvedAnklePos`).
- `AnkleToPlantOffset = (0,0,0)` en ambos pies (`LegIK` input). Por tanto, `planta == tobillo` en esta demo.
- No se calcula orientación del pie/tobillo (sin rotación, sin base local del pie, sin forward/up/right del pie).
- La posición plantar usada para diagnóstico es `lr.SolvedAnklePos.y` con comentario explícito "AnkleToPlantOffset = (0,0,0)".

### Escala
- No hay `scale.x/y/z` aplicado a geometría de pie. Los tamaños de marcador son constantes literales (`0.03f`, `0.025f`, `0.02f`).
- No hay cambio de longitud de segmentos por escala; los segmentos son líneas entre puntos.

### Actualización por frame
- Cada frame: recalcula fase (`phaseL/R`), posición procedural de cadera/pie, objetivo swing/stance, ejecuta `SolveTwoLegGroundIK`, dibuja con posiciones resueltas.
- Stance: `footTarget.y = groundY` (superficie). Swing: `footBase.y` por curva terrain-aware (`swingHump`, `swingClearance=0.08`), con clamp final `if (footBase.y < gNow) footBase.y = gNow;`.
- `groundL/groundR` para diagnóstico se toman como `evL.groundUnder` (ground bajo posición plantar actual).

### Comparación Stance vs Swing
| Aspecto | Stance | Swing |
|---|---|---|
| Objetivo Y | Forzado a superficie (`groundUnder`) | Curva procedural terrain-aware sobre suelo recorrido |
| Contacto al solver | `Supported=true`, `GroundHeight=targetSurface` | `Supported=false` (sin restricción de contacto) |
| IK de rodilla | Resuelto por `SolveTwoBoneIK` vía `LegIK` | **No** (early return en `LIK_SolveOneLeg`) |
| Marcador | Tamaño fijo | Tamaño fijo |
| Escala geometría pie | No existe geometría de pie | No existe geometría de pie |

**Conclusión de fase:** no hay evidencia de escala de pie real. El "pie" es un punto/marcador debug.

## 3. Auditoría de la cadena de pierna

### `TwoBoneIKSolver.hpp` (08-156)
- Resuelve A(root/hip), B(mid/knee), C(end/ankle) en espacio global pasado por caller.
- Longitudes: `L1 = |MidPos-RootPos|`, `L2 = |EndPos-MidPos|`; se rechazan longitudes inválidas (`<= epsilon`).
- Ley de cosenos con clamp de distancia efectiva (`minReach=|L1-L2|`, `maxReach=L1+L2`). Si fuera de rango marca `ClampedToMaxReach/MinReach` y `Reachable=false`.
- Posición de rodilla reconstruida sobre el plano de flexión (dir root->target + bendDir desde pole vector proyectado). Extremo en línea root->target a distancia efectiva.
- Conserva longitudes por construcción (usa `L1*cosA`, `L1*sinA`, distancia efectiva). No escala.
- Deltas opcionales de rotación local (SemanticPose) si hay contexto de rotación válido.
- No conoce pie/suelo/pelvis; no modifica transform/escala.

### `LegIK.hpp` (08-158)
- Coordina dos piernas y pelvis vertical. Usa `SolveTwoBoneIK` (no duplica solver).
- Contacto explícito: `FootContactInput` (`Supported`, `GroundHeight`, `GroundPoint`, `AnkleToPlantOffset`).
- `LIK_ComputeAnkleTarget`: `ground.y = GroundHeight; return ground - AnkleToPlantOffset`.
- `LIK_SolveOneLeg`:
  - Siempre aplica `pelvisDeltaY` a hip/knee/ankle de entrada.
  - Si **no soportado**: retorna `Solved=true`, `Reachable=true`, mensaje `"Swing (no contact constraint)"`, **sin llamar a `SolveTwoBoneIK`**.
  - Si soportado: construye `TwoBoneIKInput` y llama `SolveTwoBoneIK`; calcula `ContactError` con planta (`SolvedAnklePos + AnkleToPlantOffset`) vs ground.
- `SolveTwoLegGroundIK`: calcula intervalo común de `deltaY` de pelvis para piernas soportadas (alcance vertical), elige valor más cercano a 0 dentro del intervalo; si no hay intervalo común marca diagnóstico y usa compromiso clamp. Luego resuelve cada pierna.
- No hay raycasts/física. No mueve pelvis lateralmente ni rota pelvis.

### `SemanticPose.hpp`
- Pose semántica por `SemanticRoleKey`, sin índices de hueso. Rotaciones como deltas locales (`QposeLocal = QreferenceLocal * Qdelta`), root pos/rot y `BodyScale` opcional.
- No aplica a skeleton/transform por sí mismo; no calcula IK.

### `SemanticConstraints.hpp`
- Constraints no destructivos sobre `SemanticPose` (copia). Operan sobre deltas locales (angular limit por twist axis, orientation slerp, look-at por direcciones locales).
- No modifica escala, no IK, no física, no GL.

### Implicaciones para la demo
- La demo no usa `SemanticPose`/`SemanticConstraints`/`SkeletonProfile`; pasa posiciones globales directas a `LegIK`.
- El solver preserva longitudes en los casos donde se ejecuta (stance). La demo construye knee/ankle procedimentalmente; en swing no hay corrección IK.
- No hay mecanismo de escala en estos sistemas.

## 4. Auditoría de pelvis

**Evidencia (Application.cpp):**
- Base: `hipCenter = base + glm::vec3(-0.4f + walkX, 0.95f, 0.0f);` (altura Y constante 0.95, avance X lineal, Z constante 0).
- Hips: `hipL = hipCenter + (0,0,-0.12)`, `hipR = hipCenter + (0,0,0.12)`.
- `SolveTwoLegGroundIK` recibe hips/rodillas/tobillos y devuelve `res.PelvisDeltaY`; dibujo usa `res.Left/Right.SolvedHipPos` y línea de pelvis entre caderas resueltas.
- `LIK_SolveOneLeg` suma `pelvisDeltaY` a hip/knee/ankle. `SolveTwoLegGroundIK` calcula delta común para piernas soportadas (intervalo de alcance), clamp a `MaxPelvisAdjustmentUp/Down` (0.5).
- En logs capturados (Debug/Release, corrección final) `pelvisDY=0.000000` en todas las muestras.

**Qué existe realmente:**
- Traslación base en X (avance de marcha).
- Corrección vertical común de pelvis **condicional** (solo cuando el solver la necesita por alcance/contacto).

**Qué no está implementado:**
- Oscilación vertical periódica (bob).
- Desplazamiento lateral (sway).
- Rotación de pelvis (yaw/roll/pitch) por fase.
- Adaptación explícita a diferencia de alturas de terreno más allá de la corrección vertical común de alcance/contacto.
- Desplazamiento anterior/posterior independiente de `walkX`.

## 5. Comparación con locomoción habitual (referencia conceptual)

> Nota: comparación como guía de análisis, no como validación de "correctitud" absoluta.

### Stance
- **Esperado habitual:** pie bloqueado en mundo, cuerpo avanza sobre apoyo, proporciones constantes, orientación de pie coherente.
- **Demo actual:** el target se fija a superficie en stance (`Supported=true`) y el solver resuelve contacto; no hay representación de orientación de pie. No se instrumentó "foot lock" en mundo (el target se recalcula por fase/frame).
- **Estado:** parcialmente alineado para contacto vertical; foot locking/orientación no demostrados.

### Swing
- **Esperado habitual:** cadera avanza, rodilla flexiona, tobillo dorsiflexión, arco suave, pelvis acompaña, escala constante.
- **Demo actual:** arco suave terrain-aware implementado; no hay dorsiflexión/orientación de pie; rodilla en swing no sale de IK sino de guess procedural (`(hip+foot)*0.5 + (0,0,0.15)`); pelvis fija en altura base salvo delta solver.
- **Estado:** arco y clearance presentes; flexión/foot orientation/pelvis accompaniment limitados.

### Pelvis
- **Esperado habitual:** desplazamiento vertical/lateral y rotación coordinada según gait.
- **Demo actual:** solo deltaY común por alcance/contacto; sin sway/rotación/bob.
- **Estado:** mínimo funcional para demo de contacto.

## 6. Análisis de hipótesis A-G

### A. Cambio real de escala de la geometría del pie
- **Evidencia:** no hay geometría de pie; marcadores con tamaño literal fijo (`0.03/0.025/0.02`). No hay matrices de escala.
- **Archivos/funciones:** `Application.cpp` (`addMarker`, `drawLeg`).
- **Estado:** **Descartada en código de demo** (no hay escala que cambiar). No confirma percepción visual del usuario.
- **Prueba futura:** comparar tamaño en pantalla/píxeles o renderizar un pie mesh con escala constante y loggear transform.

### B. Foreshortening (acortamiento visual por perspectiva)
- **Evidencia:** cámara perspectiva (`Camera::SetPerspective`) y movimiento del pie en profundidad/altura; marcadores y segmentos cambian orientación relativa a cámara. No se midió.
- **Archivos/funciones:** `Application.cpp` (cámara/viewport), `drawLeg`.
- **Estado:** **Pendiente/no demostrada** (hipótesis compatible, sin medición).
- **Prueba futura:** fijar cámara ortográfica/lateral fija, o medir longitud proyectada en pantalla del segmento/mesh de pie.

### C. Desplazamiento incorrecto entre tobillo y punto plantar
- **Evidencia:** `AnkleToPlantOffset = (0,0,0)`; diagnóstico usa `plantarY = SolvedAnklePos.y`; marcador de suelo usa `SolvedAnklePos` vs `gpt`. No hay pie modelado separado.
- **Archivos/funciones:** `Application.cpp` (inputs `Contact.AnkleToPlantOffset`), `LegIK.hpp` (`LIK_ComputeAnkleTarget`).
- **Estado:** **No evidenciada en demo actual**; en esta demo tobillo==planta por definición.
- **Prueba futura:** introducir offset no nulo y visualizar planta real vs tobillo.

### D. Longitud efectiva de pierna por posición de pelvis inadecuada
- **Evidencia:** pelvis base fija Y=0.95; solver puede ajustar `PelvisDeltaY` pero logs mostraron 0.0. En swing no se aplica IK (early return), así que la configuración visual depende del guess.
- **Archivos/funciones:** `Application.cpp` (`hipCenter` fijo), `LegIK.hpp` (`SolveTwoLegGroundIK`, `LIK_SolveOneLeg`).
- **Estado:** **Parcialmente plausible / pendiente**. Puede afectar apariencia de la cadena, pero no prueba "pie más pequeño".
- **Prueba futura:** loggear distancia hip-ankle vs (L1+L2) y efecto de deltaY en swing/stance.

### E. Falta de flexión de rodilla durante Swing
- **Evidencia:** en swing `LIK_SolveOneLeg` retorna sin `SolveTwoBoneIK`; la rodilla dibujada es `kneeL = (hipL + footL)*0.5 + (0,0,0.15)` (guess fijo relativo). No hay control de flexión por fase más allá de esa construcción.
- **Archivos/funciones:** `LegIK.hpp` (early return swing), `Application.cpp` (knee guess).
- **Estado:** **Confirmada como limitación de implementación** (no flexión IK en swing). Relación con percepción "pie pequeño": **no demostrada**.
- **Prueba futura:** resolver IK también en swing hacia target (sin contacto) y comparar ángulo de rodilla/longitud visual.

### F. Inconsistencia entre transformaciones locales y globales
- **Evidencia:** la demo trabaja en posiciones globales simples; no aplica jerarquía local/global de transforms para la pierna. `LegIK`/solver reciben posiciones globales.
- **Archivos/funciones:** `Application.cpp`, `LegIK.hpp`, `TwoBoneIKSolver.hpp`.
- **Estado:** **No evidenciada** en esta demo.
- **Prueba futura:** al integrar con skeleton real, comparar local/global y aplicar deltas semánticos.

### G. Error en la geometría o representación de la demo
- **Evidencia:** la representación es mínima (sin pie/ankle-foot geometry, sin orientación). Esto puede inducir interpretación visual ambigua.
- **Archivos/funciones:** `Application.cpp` (`drawLeg`, `addMarker`).
- **Estado:** **Confirmada como limitación de representación** (no como bug de escala). Impacto en percepción: **plausible, no medido**.
- **Prueba futura:** dibujar un "pie" (caja/triángulo) de dimensiones constantes orientado al tobillo/suelo.

## 7. Causa raíz (si demostrable)

- **Demostrable por código:** no existe cambio de escala del pie en la demo; no hay geometría de pie escalable. También es demostrable que la pelvis base es fija y que la rodilla en swing no se resuelve por IK (early return).
- **No demostrable solo con inspección estática:** que la percepción del usuario ("pie se hace pequeño") se deba a perspectiva/foreshortening o a la falta de geometría de pie. Eso requiere validación visual instrumentada.
- **Causa raíz más fuerte (demostrada):** representación de demo incompleta para interpretar el pie (solo marcador de tobillo/planta) + locomoción procedural simplificada (pelvis fija, sin orientación de pie, swing sin IK de rodilla).

## 8. Arquitectura recomendada (sin implementar)

Aprovechar lo existente:
- **Existe:** `TwoBoneIKSolver` (IK analítico 2 huesos), `LegIK` (contacto suelo + ajuste pélvico vertical común + aplicación opcional a `SemanticPose`), `SemanticPose`/`SemanticConstraints` (pose semántica/no destructiva).
- **Falta para locomoción más completa:** orquestación de gait y representación/orientación de pie.

Separación sugerida (evolutiva):
1. **Gait Cycle:** fase, duty factor, sincronización L/R, eventos (heel strike/toe off) — falta.
2. **Foot Trajectory:** genera targets swing/stance (ya hay base procedural; falta generalizar y desacoplar de demo).
3. **Foot Locking:** mantener pie de apoyo fijo en mundo durante stance — falta.
4. **Pelvis Adaptation:** bob/sway/rotación y adaptación a terreno (hoy solo deltaY común en `LegIK`) — parcial/falta.
5. **Leg IK:** resolver cadera-rodilla-tobillo (existe: `TwoBoneIKSolver`/`LegIK`).
6. **Foot Orientation:** orientación plantar/tobillo y dorsiflexión — falta.
7. **Ground Contact:** entrada de contacto/altura (hoy explícita) y validación — parcial.

No duplicar `TwoBoneIKSolver`, `LegIK` ni `SemanticPose`. Extender por composición.

## 9. Pruebas futuras propuestas

**Numéricas (automatizables):**
- Longitud `|hip-knee|` y `|knee-ankle|` constantes por frame (stance y swing).
- Distancia marcador/mesh de pie: dimensiones constantes.
- `penetrationDepth` y `ContactError` dentro de tolerancia en stance.
- Foot lock: posición XZ/Y del pie de apoyo constante durante stance.
- Ángulo de rodilla: mínimo en swing mayor que en stance (flexión).
- Pelvis: continuidad (sin saltos > umbral) y, si se añade bob/sway, rango esperado.
- Comparar Debug/Release logs/métricas.

**Visual/debug:**
- Dibujar pie como triángulo/caja con longitud fija (talón-punta) y eje local.
- Mostrar ejes del tobillo y vector plantar.
- Trazar trayectoria del tobillo y del punto plantar.
- Mostrar `L1/L2`, ángulo rodilla, `pelvisDY`, fase y estado de soporte por texto/log.
- Vista lateral/ortográfica para descartar foreshortening.

## 10. Archivos que habría que modificar en una futura implementación (si se autoriza)

Dependiendo del alcance aprobado:
- `Engine/Core/Application.cpp` (demo/visualización: geometría de pie, pelvis, uso de IK en swing, diagnósticos).
- `Engine/Animation/LegIK.hpp` (solo si se decide cambiar política swing/contacto/pelvis; no duplicar solver).
- `Engine/Animation/TwoBoneIKSolver.hpp` (solo si se encuentra bug real; no esperado por esta auditoría).
- Posible nuevo módulo de locomoción procedural (p. ej. gait/foot trajectory) bajo `Engine/Animation/` o `Engine/Systems/` según arquitectura definida.
- Tests en `Tests/Pure/Animation/` para invariantes de longitud/fase/foot lock.
- `Docs/Diagnostics/...` con evidencia.

## 11. Limitaciones y aspectos no demostrables

- No se ejecutó la App (restricción de la tarea); no hay evidencia visual nueva.
- No se puede confirmar la percepción reportada ("pie más pequeño") como artefacto de perspectiva sin captura visual controlada.
- No se evaluó integración con skeleton real/SemanticPose en runtime de esta demo (la demo usa posiciones procedurales).
- No se modificó código; no se validaron correcciones.

**Estado final:** investigación completada (estática). Sin cambios de código. Sin commits.
