# 08-175AJ — Diagnóstico runtime de transforms en Rigid Attachments

## Trabajo realizado

- Se revisaron `Docs/Diagnostics/08-175AI_Yanagi_SkeletonProfile_Runtime_Audit.md` y `prompt.md` (08-175AI). Se aprovecharon hallazgos estáticos previos (perfil header-only, construcción en `Application.cpp`, rutas dinámicas con `buildPath`, asociación `RootPelvis` registrada).
- Se inspeccionó el flujo real en `Engine/Core/Application.cpp` (demo `08-175Y`): construcción de arrays DFS (`nodeNames/nodeParents/bindLocals`), cálculo de `globals` bind-pose, resolución de sockets (`FindSocket`/`ResolveSocketBoneRef`/`ResolveSocketBoneRefNodeIndex`/`EvaluateSocketGlobalTransform`), y aplicación vía `KomaEngine::Core::UpdateRigidAttachment`.
- Se añadió instrumentación temporal **solo en la demo** (`KOMA_RIGID_ATTACHMENT_DEMO=1`) para loguear por socket: resolución, cadena de padres, global del socket, world del personaje, offset local, world esperado, world real y diferencia. La instrumentación se eliminó tras capturar los datos y se recompiló Debug.
- Ejecución real: `build\debug\App\App.exe` con `KOMA_RIGID_ATTACHMENT_DEMO=1` (captura de logs de inicio). No se pudo automatizar pulsación de teclas GLFW; la secuencia 1/2/3 se simuló en init evaluando/aplicando/restaurando cada socket (misma ruta `UpdateRigidAttachment`).
- Validación: `cmake --build --preset windows-debug` OK. `ctest --test-dir build/debug --output-on-failure` → `100% tests passed, 0 tests failed out of 41`.

## Resultados

Character world (instancia): `pos=(0.000000, -0.979000, -4.000000)`, escala de personaje 0.01 (confirmada por `expected/actual world scale=0.01`).

| Socket | Resuelto | Nodo (idx/nombre) | Cadena padre | Socket global pos (model) / scale | Extra local pos / rot(wxyz) | World esperado | World real | Diff | Aplicado |
|---|---|---|---|---|---|---|---|---:|---|
| `hand.right` | OK | `59 / Bip001 R Hand` | `RootNode <- Avatar_Female_Size03_Yanagi <- Bip001 <- Bip001 Pelvis <- ... <- Bip001 R Hand` | `(-40.1078, 102.9963, -4.9827) / (100,100,100)` | `(0,10,0) / (1,0,0,0)` | `(-0.3280, -0.0173, -4.0500)` | `(-0.3280, -0.0173, -4.0500)` | `(0,0,0) len=0` | sí |
| `back` | OK | `55 / Bip001 Spine2` | `RootNode <- Avatar_Female_Size03_Yanagi <- Bip001 <- Bip001 Pelvis <- Bip001 Spine <- Bip001 Spine1 <- Bip001 Spine2` | `(-1200.0010, 295.9221, 986.2950) / (100,100,100)` | `(-8,0,0) / (0.707107,0.707107,0,0)` | `(-12.0000, 1.9014, 5.8768)` | `(-12.0000, 1.9014, 5.8768)` | `(0,0,0) len=0` | sí |
| `hip` | OK | `11 / Bip001 Pelvis` | `RootNode <- Avatar_Female_Size03_Yanagi <- Bip001 <- Bip001 Pelvis` | `(-1000.0014, 104.6490, -501.0476) / (100,100,100)` | `(12,0,5) / (0.707107,0.707107,0,0)` | `(-9.9500, 0.1875, -9.0084)` | `(-9.9500, 0.1875, -9.0084)` | `(0,0,0) len=0` | sí |

Hechos comprobados:
- Los 3 sockets se resuelven al nodo correcto (nombre, índice y cadena de padres coherentes). `duplicatesInModel=1` para cada nombre.
- `EvaluateSocketGlobalTransform` devuelve OK para los 3.
- `expectedWorld == actualWorld` (diff 0) para los 3: `UpdateRigidAttachment` aplica exactamente la fórmula esperada (sin doble aplicación de escala/caracter, sin acumulación en esta prueba). El scale world final es `0.01` (coherente con 08-175AD).
- `hand.right` queda cerca del personaje (~0.33 m en X desde el origen del personaje). `back` y `hip` quedan a ~10–12 m del personaje.

## Diagnóstico

**Primera divergencia (demostrada):** está en los **globals de nodos bind-pose** usados para evaluar sockets (`raY.globals`, calculados por DFS desde `characterModel->RootNode` con `node.LocalTransform`), no en la resolución de socket ni en la composición/aplicación del attachment.

- Para `hand.right`, el global model-space es cercano al cluster visual del personaje (`-40,103,-5` en unidades de modelo). Para `hip`/`back` los globals son `(-1000,105,-501)` y `(-1200,296,986)` respectivamente: posiciones muy alejadas y mutuamente incoherentes con la mano dentro de un mismo esqueleto bind-pose (mano a ~0.4 m del origen de modelo vs pelvis a ~11 m). Al multiplicar por la escala del personaje (0.01) se convierten en offsets de ~10–12 m en mundo, que coinciden con el síntoma visual.
- La ruta de parenting/aplicación no muestra error: `actualWorld == expectedWorld`, parent/owner correctos (`CharacterInst` / `RigidTestSword_08-175Y`), escala final correcta.

**Causa raíz (demostrada con evidencia disponible):** los sockets `back/hip` se evalúan contra globals DFS que ubican esos huesos lejos del espacio donde se encuentra la mano/personaje renderizado; por tanto la posición mundial resultante es “correcta” matemáticamente pero incorrecta visualmente. Esto descarta como causa primaria: resolución de referencia, asociación semántica faltante, doble escala, o mismatch expected/actual en `RigidAttachment`.

**Hipótesis pendientes (no demostradas):** por qué los globals bind-pose de pelvis/spine2 difieren del cluster de la mano en este modelo (p. ej. origen/transform del rig en FBX distinto al esperado, nodo raíz/armature con traslación grande, o discrepancia entre espacio de nodo de escena y espacio usado por skinning para esa rama). Confirmarlo requiere inspección adicional del FBX/nodos (fuera de esta tarea, sin cambios).

## Estado del proyecto

- Archivos modificados: `Engine/Core/Application.cpp` (instrumentación temporal añadida y **eliminada**; estado final equivalente al original funcionalmente), `prompt.md` (actualizado por indicaciones previas de la sesión).
- Archivos creados o eliminados: creado `Docs/Diagnostics/08-175AJ_Runtime_Transform_Audit.md`. (Archivos temporales de diagnóstico locales `_demo_out*.txt/_demo_err*.txt/_run_demo_diag.py/_revert_diag.py/_tmp_prompt.txt` generados durante la ejecución; deben eliminarse y no forman parte del entregable.)
- Resultado de compilación Debug: **OK** (`cmake --build --preset windows-debug`).
- Resultado de CTest: **OK** (`ctest --test-dir build/debug --output-on-failure` → 100%, 0/41 fallos).
- Resultado de la ejecución real de la demo: **ejecutada** con `KOMA_RIGID_ATTACHMENT_DEMO=1` (logs de inicio capturados). No se pudo automatizar input GLFW 1/2/3; se validó la ruta de evaluación/aplicación por socket en init. Comprobación visual humana interactiva: **pendiente**.
- Confirmación de que offsets y rotaciones permanecen intactos: **sí** (no se modificaron `offsetHand/Back/Hip` ni `rotHand/Back/Hip`; valores registrados coinciden con el código).
- Confirmación de que no se crearon commits: **sí**.

## Entrega

- Resumen: los 3 sockets resuelven bien; `expected==actual` (math/attachment OK); el desplazamiento de `back/hip` proviene de globals bind-pose de esos nodos ubicados lejos del personaje (evidencia runtime), no de resolución ni de parenting/escala.
- Informe: `Docs/Diagnostics/08-175AJ_Runtime_Transform_Audit.md`.
- **No se implementó ninguna corrección.**
