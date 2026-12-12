# 08-177 — Auditoría de correspondencia izquierda/derecha del retargeting (A/B/C → Yanagi)

**Fecha:** 2026-12-12  
**Tipo:** Diagnóstico técnico, solo lectura.  
**Estado:** COMPLETADO (evidencia numérica; sin cambios de producción)  
**Entregable:** `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_Left_Right_Retargeting_Audit.md`

---

## 1. Objetivo

Investigar si existe una inversión de lateralidad durante el pipeline de retargeting A/B/C hacia Yanagi: que los movimientos del lado izquierdo terminen aplicados al lado derecho y viceversa.

## 2. Restricciones cumplidas

- Solo diagnóstico: no se implementaron correcciones.
- No se modificaron archivos de producción, shaders, BIN, NPZ ni FBX.
- No se modificaron APIs, bindings, arquitectura ni dependencias.
- Sin `git restore/reset/clean` ni commits. Cambios del working tree preservados.

## 3. Convenciones de lateralidad detectadas por etapa

### Etapa 1 — Datos de origen (BIN, NPZ convertido)
| Artículo | Convención | Evidencia |
|---|---|---|
| Eje lateral | X | X negativo = lado izquierdo del sujeto; X positivo = lado derecho |
| `L_*` joints | X negativo | Frame 0: L_Arm_anchor X=-20.0, L_Leg_anchor X=-12.9 (todos los frames, variantes A/B/C) |
| `R_*` joints | X positivo | Frame 0: R_Arm_anchor X=+19.6, R_Leg_anchor X=+14.1 |
| Conversión H36M→KomaEngine | `X_engine = X_H36M` (L/R preservado) | `08-177B_Coordinate_Conversion_Validation.md`, det=+1, sin reflexión |
| Mirada del sujeto | +Z (delante) | Los datos fuente ya están en el espacio de KomaEngine |

**Conclusión Etapa 1:** Los datos de origen son **correctos**: lado izquierdo del sujeto en X negativo, lado derecho en X positivo. No hay inversión en la fuente.

### Etapa 2 — Conversión de coordenadas y convenciones de ejes
- Matriz `M = [[1,0,0],[0,0,1],[0,-1,0]]` (rotación propia, det=+1).
- `X` preservado → lateralidad no invertida.
- Validado en `08-177B`: LWrist X=-0.611, RWrist X=+0.644 (frame 48 convertido). **No hay inversión L/R.**

**Conclusión Etapa 2:** Sin inversión. La conversión preserva L/R deliberadamente.

### Etapa 3 — Construcción de `SemanticPose` (Left / Right)
Mappings del demo (`Application.cpp`, `avd177Init`):

| SemanticRole | Laterality | BoneRef (Yanagi path) |
|---|---|---|
| Shoulder | Left | `.../Bip001 L UpperArm` |
| Shoulder | Right | `.../Bip001 R UpperArm` |
| Elbow | Left | `.../Bip001 L Forearm` |
| Elbow | Right | `.../Bip001 R Forearm` |
| Hip | Left | `.../Bip001 L Thigh` |
| Hip | Right | `.../Bip001 R Thigh` |
| Knee | Left | `.../Bip001 L Calf` |
| Knee | Right | `.../Bip001 R Calf` |

Los role keys usan `Laterality::Left`/`Right` correctamente asociados a los huesos `L_`/`R_` por nombre.

**Conclusión Etapa 3:** El mapeo semántico es nominalmente correcto (`Left`→hueso `L_*`, `Right`→hueso `R_*`).

### Etapa 4 — Resolución de roles semánticos hacia huesos de Yanagi
Resolución por `BoneRef::FromPathString` + búsqueda DFS de `node.Name == LeafName`. Los paths usan el prefijo completo `RootNode/Avatar_Female_Size03_Yanagi/Bip001/...`. Verificado que los 8 nodos se resuelven (8/8 roles aplicados por variante en el diagnóstico previo).

**Conclusión Etapa 4:** Sin intercambio de índices en la resolución; cada rol resuelve a su hueso nombrado.

### Etapa 5 — Aplicación de rotaciones y propagación jerárquica
`ApplySemanticPoseToRig`: `QposeLocal = QrefLocal · Qdelta`, TRS = T·R·S, globales = padre·hijo. No hay intercambio L/R en este paso; cada rotación se aplica al nodo resuelto.

**Conclusión Etapa 5:** Sin inversión en la aplicación.

### Etapa 6 — Construcción de matrices de skinning
`BuildSkinningData`: `skinMatrices[bi] = globalNodeMatrices[bone.modelNodeIndex] · inverseBind`. Cada hueso se mapea a su `modelNodeIndex` del esqueleto importado. No hay remapeo L/R.

**Conclusión Etapa 6:** Sin inversión en el skinning.

## 4. Tabla de correspondencia origen → SemanticPose → hueso Yanagi

| Cadena origen (NPZ) | SemanticRole/Lat | Hueso Yanagi (path) | modelNodeIndex (bind) |
|---|---|---|---|
| `left_shoulder` | Shoulder/Left | `.../Bip001 L UpperArm` | resuelto |
| `right_shoulder` | Shoulder/Right | `.../Bip001 R UpperArm` | resuelto |
| `left_elbow` | Elbow/Left | `.../Bip001 L Forearm` | resuelto |
| `right_elbow` | Elbow/Right | `.../Bip001 R Forearm` | resuelto |
| `left_hip` | Hip/Left | `.../Bip001 L Thigh` | resuelto |
| `right_hip` | Hip/Right | `.../Bip001 R Thigh` | resuelto |
| `left_knee` | Knee/Left | `.../Bip001 L Calf` | resuelto |
| `right_knee` | Knee/Right | `.../Bip001 R Calf` | resuelto |

Todos los 8 huesos se resuelven al nodo esperado por nombre de path.

## 5. Evidencias numéricas (frames 0, 48, 96, 144)

### Datos de origen (BIN) — lado izquierdo = X negativo, derecho = X positivo (confirmado en A/B/C)

| Frame | L_Arm_mid X | R_Arm_mid X | L_Leg_mid X | R_Leg_mid X |
|---|---|---|---|---|
| 0 | -31.97 | +30.99 | -29.55 | +25.91 |
| 48 | -41.54 | +41.32 | -13.70 | +15.50 |
| 96 | -31.59 | +28.62 | -10.09 | +7.38 |
| 144 | -33.16 | +24.01 | -8.11 | +5.48 |

La separación izquierda/derecha es consistente en todos los frames y variantes.

### Bind pose de Yanagi — INVERSIÓN detectada en el asset FBX

| Hueso (por nombre) | Posición global bind (X) | Lado físico real | ¿Nombre coincide con posición? |
|---|---|---|---|
| `Bip001 L UpperArm` | +10.54 | DERECHO | **NO** (invertido) |
| `Bip001 R UpperArm` | -10.55 | IZQUIERDO | **NO** (invertido) |
| `Bip001 L Thigh` | +8.90 | DERECHO | **NO** (invertido) |
| `Bip001 R Thigh` | -8.90 | IZQUIERDO | **NO** (invertido) |

Orientación del personaje en bind: mira **+Z** (spine pelvis→head tiene Z=+0.394). Por tanto, el lado izquierdo del personaje es **-X** y el derecho es **+X**.

**Conclusión numérica clave:** En el FBX de Yanagi, los huesos llamados `L_*` están físicamente en el lado derecho del personaje (X positivo) y los `R_*` en el lado izquierdo (X negativo). Los nombres L/R del esqueleto están **invertidos respecto a sus posiciones físicas** en el bind pose.

## 6. Posibles puntos de inversión

| Etapa | ¿Inversión? | Detalle |
|---|---|---|
| 1. Datos origen | No | L/R correctos en X |
| 2. Conversión ejes | No | det=+1, X preservado |
| 3. SemanticPose (L/R) | No | Mapeo nominal correcto por nombre |
| 4. Resolución huesos | No | Resuelve por path/nombre correcto |
| 5. Aplicación rotaciones | No | Aplica al nodo resuelto |
| 6. Skinning matrices | No | Mapea por modelNodeIndex |

**Primera (y única) etapa donde aparece la inversión: los datos del asset FBX de Yanagi (bind pose), antes incluso del retargeting.** Los nombres de hueso `L_*`/`R_*` no coinciden con el lado físico del personaje.

### Interpretación visual
Dado que el retargeter reconstruye orientación desde **direcciones** (hombro→codo, etc.) y no de posiciones absolutas, una rotación reconstruida para "Shoulder Left" se aplica al hueso llamado `Bip001 L UpperArm`, que físicamente está en el lado derecho del personaje. Esto produce una **inversión aparente izquierda/derecha en pantalla** respecto a la fuente, aunque internamente el pipeline no haga ningún swap.

Nota adicional: la conversión H36M→KomaEngine preserva X (lateralidad), pero la fuente MotionBERT/H36M puede tener su propia convención de "izquierda del sujeto" vs "izquierda de cámara" (08-177B notó asimetría L/R en MotionBERT: R_Thigh 0.544 m vs L_Thigh 0.391 m). Eso es del dato fuente, no del retargeter.

## 7. Diagnóstico de la causa más probable

No hay inversión introducida por el pipeline de retargeting de KomaEngine (etapas 3-6). La correspondencia L/R es coherente por nombre en todo el pipeline. La inversión aparente visual proviene del **asset FBX de Yanagi**, donde los huesos `L_*` y `R_*` están colocados en lados físicos opuestos a lo que indican sus nombres (personaje mira +Z; L_UpperArm en X=+10.54 = lado derecho físico).

Si el usuario observa que "el movimiento izquierdo se ve a la derecha", esto es consecuencia del命名 del asset, no de un bug del retargeter.

## 8. Nivel de certeza y limitaciones

- **Certeza alta** de que los datos de origen y el pipeline de KomaEngine no introducen inversión (evidencia numérica directa: X signs, det=+1, 8/8 roles aplicados, mappings por path).
- **Limitación:** no se realizó validación visual humana interactiva (entorno sin captura automática de frames de pantalla). La conclusión de "inversión aparente en pantalla" se infiere del bind pose del asset, no de una observación directa de la malla deformada.
- **Limitación:** la convención de "izquierda del sujeto" de MotionBERT/H36M no fue verificada contra el vídeo fuente; 08-177B ya señaló asimetría L/R en el dato fuente que requiere verificación contra vídeo.
- El diagnóstico se basó en el bind pose estático del FBX; no se midieron las posiciones globales animadas por frame (requeriría carga GL del modelo, fuera del alcance de diagnóstico solo-lectura sin contexto OpenGL).

## 9. Recomendación del siguiente paso (sin implementar cambios)

1. **Validación visual interactiva:** Ejecutar `KOMA_ANATOMICAL_VARIANT_DEMO=1`, alternar `1`/`2`/`3` y observar si el movimiento del brazo izquierdo del sujeto aparece en el brazo izquierdo del personaje o en el derecho. Capturar pantalla para comparar.
2. Si se confirma la inversión visual, la corrección no debe ir en el retargeter (que es correcto por nombre), sino en el mapeo de roles semánticos de Yanagi (swap de `L_`/`R_*` en `avd177Init` o en la definición del perfil del esqueleto) **o** revisar si el asset FBX debería reetiquetarse. Esta decisión es de producto/arte, no se implementa en esta tarea.
3. Verificar contra el vídeo fuente si la asimetría L/R observada en MotionBERT (R_Thigh más largo que L_Thigh) es real del dato o una convención de cámara.

No se realizan commits.
