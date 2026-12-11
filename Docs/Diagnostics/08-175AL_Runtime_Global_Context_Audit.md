# 08-175AL — Auditoría del contexto runtime de NodeGlobalMatrices

## Trabajo realizado

- Leídos: `Docs/Diagnostics/08-175AI_Yanagi_SkeletonProfile_Runtime_Audit.md`, `08-175AJ_Runtime_Transform_Audit.md`, `08-175AK_Yanagi_Transform_Hierarchy_Audit.md`, y código real de evaluación: `Engine/Rig/SkeletonSocket.hpp` (`ResolveSocketBoneRefNodeIndex`, `EvaluateSocketGlobalTransform`), `Engine/Rig/SkeletonProfile.hpp` (wrappers), `Engine/Core/RigidAttachment.hpp`/`Application.cpp` (demo 08-175Y).
- Instrumentación temporal **solo en demo** (`KOMA_RIGID_ATTACHMENT_DEMO=1`, `Engine/Core/Application.cpp`), eliminada tras la captura:
  - log en init del contexto (`NodeGlobalMatrices` puntero/data/size) y valores de idx 11/55/59.
  - secuencia simulada de cambio de socket por la ruta real `SetRigidAttachmentSocket` (mismo código que las teclas 1/2/3): `hand.right -> back -> hip -> hand.right`, con log BEFORE/AFTER (buffer + globals 11/55/59) y log del resultado de `EvaluateSocketGlobalTransform` por socket.
  - log periódico por frame (frame 0 y 120) del contexto usado por `UpdateRigidAttachment` y valores 11/55/59.
- Ejecución real: `build\debug\App\App.exe` con `KOMA_RIGID_ATTACHMENT_DEMO=1` (logs de inicio + secuencia simulada + frames). No se pudo automatizar input GLFW; se ejercitó la misma ruta de código de cambio de socket (`SetRigidAttachmentSocket` / `EvaluateSocketGlobalTransform`).
- Validación tras limpiar instrumentación: `cmake --build --preset windows-debug` OK; `ctest --test-dir build/debug --output-on-failure` → `100% tests passed, 0/41`.

## Resultados

### 1) Buffer/contexto usado (idéntico en todos los casos)

- `ctx.NodeGlobalMatrices == &raY.globals` (mismo objeto). `globals.data()` constante en toda la captura: `1964105289760`, `size=251`.
- INIT / BEFORE/AFTER de cada switch / FRAME(0,120): mismo `data`, mismo `size`. **No hay cambio de buffer ni swap de contexto.**

### 2) Valores de globals 11/55/59 en el buffer (correctos, estables)

| Momento | idx 11 `Bip001 Pelvis` gp | idx 55 `Bip001 Spine2` gp | idx 59 `Bip001 R Hand` gp |
|---|---|---|---|
| INIT | (0.000000, 96.078682, -1.123785) | (0.000043, 122.307434, 1.482455) | (-40.107750, 102.996262, -4.982749) |
| BEFORE/AFTER `hand.right` | igual | igual | (-40.107750, 102.996262, -4.982749) |
| BEFORE/AFTER `back` | igual | igual | (-40.107750, 102.996262, -4.982749) |
| BEFORE/AFTER `hip` | igual | igual | (-40.107750, 102.996262, -4.982749) |
| FRAME 0 (hand.right) | igual | igual | (-39.468414, 102.981560, -9.625010) *(anim)* |
| FRAME 120 (hand.right) | igual | igual | (-38.355072, 105.052673, -19.831354) *(anim)* |

- Los globals de Pelvis/Spine2 en el buffer son correctos y **no mutan**. El de R Hand cambia levemente por animación (esperado), confirmando que el buffer activo es el recomputado por frame.

### 3) Resultado de `EvaluateSocketGlobalTransform` (aquí aparece la divergencia)

| Socket | nodo resuelto (AJ) | global[buffer] del nodo (correcto) | T devuelto por `EvaluateSocketGlobalTransform` | ¿coincide con buffer? |
|---|---:|---|---|---|
| `hand.right` | 59 `Bip001 R Hand` | (-40.1078, 102.996, -4.983) | (-40.107750, 102.996262, -4.982749) | **sí** |
| `back` | 55 `Bip001 Spine2` | (0.000043, 122.307, 1.482) | (-1200.000977, 295.922119, 986.294983) | **NO** |
| `hip` | 11 `Bip001 Pelvis` | (0.000000, 96.079, -1.124) | (-1000.001404, 104.648987, -501.047577) | **NO** |

Los valores devueltos para `back/hip` son exactamente los "globals anómalos" observados en 08-175AJ.

## Diagnóstico

**Primera divergencia localizada (demostrada):** dentro de `EvaluateSocketGlobalTransform` (`Engine/Rig/SkeletonSocket.hpp`), no en el buffer ni en la selección de contexto.

- El contexto/buffer es correcto y estable (mismo `data`, valores correctos para 11/55/59 antes/después y por frame). Se descarta: buffer incorrecto, swap de contexto, mutación de globals del buffer, o ruta que use otro `NodeGlobalMatrices`.
- `EvaluateSocketGlobalTransform` resuelve el índice del nodo y hace: `return boneGlobal * socket.LocalTransform();` (línea 142). Devuelve por tanto **`boneGlobal * LocalTransform del socket`**, no el global del hueso a secas.
- Los sockets de la demo definen `LocalPosition` en unidades de modelo (`Application.cpp`): `hand.right {0,0,0}`, `back {0,10,-12}`, `hip {0,-5,-10}` (LocalRotation identidad).
- Los `boneGlobal` contienen la escala/orientación FBX del nodo (~S=100, rotación de eje de `Avatar_Female_Size03_Yanagi/Bip001`). Al componer `boneGlobal (con escala 100) * translate(LocalPosition)`, el offset local del socket queda amplificado ~100x y rotado por la orientación del hueso, produciendo el gran desplazamiento:
  - hip: `boneGlobal(Pelvis) * T(0,-5,-10)` → T resultante `(-1000.001, 104.649, -501.048)` (coincide exacto).
  - back: `boneGlobal(Spine2) * T(0,10,-12)` → `(-1200.001, 295.922, 986.295)` (coincide exacto).
  - hand.right: offset (0,0,0) → devuelve el global del hueso sin desplazamiento (coincide).
- Esto explica por completo 08-175AJ/AK: `expectedWorld == actualWorld` (diff 0) porque ambos lados usaban el mismo resultado evaluado; hand.right correcto; back/hip desplazados; globals bind-pose del buffer siempre correctos.

**Causa raíz (demostrada):** los `LocalPosition` de los sockets `back/hip` (model units) se interpretan a través de `boneGlobal * socket.LocalTransform()`, donde `boneGlobal` incluye la escala FBX (~100) y la orientación de hueso; esto amplifica y desorienta el offset. No es un error de buffer/contexto de globals.

**Nota de alcance (sin corrección):** el punto de diseño afectado es cómo/ en qué espacio debe aplicarse el offset local del socket frente a globals de hueso que llevan escala FBX embebida (evaluación del socket vs. composición en `RigidAttachment`). No se implementó ninguna corrección.

## Estado

- Archivos modificados: ninguno (instrumentación temporal añadida y eliminada; estado final sin cambio funcional respecto al inicio de la tarea).
- Archivos temporales creados y eliminados: `_tmp_prompt3.txt`, `_revert_al.py`, `_demo_al.txt`, `_demo_al_err.txt`.
- Archivo de informe creado: `Docs/Diagnostics/08-175AL_Runtime_Global_Context_Audit.md`.
- Compilación Debug: OK (`cmake --build --preset windows-debug`).
- CTest: OK (`ctest --test-dir build/debug --output-on-failure` → 100%, 0/41).
- Demo runtime: ejecutada con `KOMA_RIGID_ATTACHMENT_DEMO=1` (captura real). Cambio de socket ejercitado por ruta real de código (secuencia simulada); input GLFW manual no automatizable.
- Offsets/rotaciones/assets/datos de Yanagi: **sin cambios**. Commits: **ninguno**.

## Siguiente paso sugerido (diagnóstico ya resuelto en origen)

Con la causa aislada, el siguiente paso (cuando se pida corrección) es definir la semántica correcta del offset de socket respecto a globals con escala FBX (p. ej. aplicar offset en espacio de hueso sin heredar la escala FBX, o normalizar el espacio), y validar con la demo 1/2/3. No realizado aquí.