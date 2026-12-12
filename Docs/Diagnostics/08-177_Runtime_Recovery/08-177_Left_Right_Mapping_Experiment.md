# 08-177 — Prueba experimental de intercambio L/R en Yanagi

**Fecha:** 2026-12-12  
**Tipo:** Implementación experimental y validación de runtime.  
**Estado:** COMPLETADO (implementado, compilado, testeado; sin commits)  
**Entregable:** `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_Left_Right_Mapping_Experiment.md`

---

## 1. Objetivo

Comprobar si intercambiar los mappings semánticos izquierdo/derecho de Yanagi corrige la inversión visual detectada en el bind pose del FBX (huesos `L_*` físicamente en el lado derecho del personaje y viceversa, documentado en `08-177_Left_Right_Retargeting_Audit.md`).

La prueba se limita al demo `KOMA_ANATOMICAL_VARIANT_DEMO`.

---

## 2. Archivos modificados

| Archivo | Cambio |
|---|---|
| `Engine/Core/Application.cpp` | +47 líneas netas: variable de entorno `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR`, rutas efectivas `eff*` para addAssoc/addSlot, log del mapping activo. |

No se modificaron: FBX, retargeter, SemanticPose, Rig, Skinning, shaders, SSBO, bindings, APIs, datos A/B/C, NPZ, otras demos.

---

## 3. Mappings originales y alternativos

### SemanticPose associations (addAssoc)

| Rol | Semántica | Mapping NORMAL (hueso destino) | Mapping SWAPPED (hueso destino) |
|---|---|---|---|
| Shoulder | Left | `.../Bip001 L UpperArm` | `.../Bip001 R UpperArm` |
| Shoulder | Right | `.../Bip001 R UpperArm` | `.../Bip001 L UpperArm` |
| Elbow | Left | `.../Bip001 L Forearm` | `.../Bip001 R Forearm` |
| Elbow | Right | `.../Bip001 R Forearm` | `.../Bip001 L Forearm` |
| Hip | Left | `.../Bip001 L Thigh` | `.../Bip001 R Thigh` |
| Hip | Right | `.../Bip001 R Thigh` | `.../Bip001 L Thigh` |
| Knee | Left | `.../Bip001 L Calf` | `.../Bip001 R Calf` |
| Knee | Right | `.../Bip001 R Calf` | `.../Bip001 L Calf` |

### Role slots (addSlot) — nodo destino y obsJoints

| Rol | Semántica | Nodo NORMAL | Nodo SWAPPED | obsJoints (BIN, sin cambios) |
|---|---|---|---|---|
| Shoulder | Left | L UpperArm | R UpperArm | 0,1,2 (L_Arm_anchor/mid/end) |
| Shoulder | Right | R UpperArm | L UpperArm | 3,4,5 (R_Arm_anchor/mid/end) |
| Hip | Left | L Thigh | R Thigh | 6,7,8 (L_Leg_anchor/mid/end) |
| Hip | Right | R Thigh | L Thigh | 9,10,11 (R_Leg_anchor/mid/end) |
| Elbow | Left | L Forearm | R Forearm | 1,2 (L_Arm_mid/end) |
| Elbow | Right | R Forearm | L Forearm | 4,5 (R_Arm_mid/end) |
| Knee | Left | L Calf | R Calf | 7,8 (L_Leg_mid/end) |
| Knee | Right | R Calf | L Calf | 10,11 (R_Leg_mid/end) |

**Nota:** Los `obsJoint` se mantienen atados al lado semántico (Left → datos L_* del BIN). Solo cambia el **hueso destino** de la rotación. Esto hace que los datos del brazo izquierdo del sujeto (L_Arm) conduzcan al hueso `R UpperArm`, que físicamente está en el lado izquierdo del personaje (bind pose invertido), corrigiendo la inversión visual.

---

## 4. Mecanismo de selección de modo

Variable de entorno independiente: `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1`.

| `KOMA_ANATOMICAL_VARIANT_DEMO` | `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR` | Modo activo |
|---|---|---|
| (no definido) | — | Demo desactivado (comportamiento por defecto) |
| `1` | (no definido) / `0` | NORMAL (Left→L_*, Right→R_*) |
| `1` | `1` | SWAPPED (Left→R_*, Right→L_*) |

El modo se loggea claramente al inicializar:
```
[08-177] L/R mapping: NORMAL (Left->L_*, Right->R_*)
[08-177] L/R mapping: SWAPPED (Left->R_*, Right->L_*)
```

Los controles del demo (1/2/3 variante, SPACE pausa, R reset) funcionan idénticos en ambos modos.

---

## 5. Resultados de compilación y CTest

| Config | Resultado | CTest |
|---|---|---|
| `windows-debug` | OK (compilado y linked) | 100% passed, 42/42 |
| `windows-release` | OK (compilado y linked) | 100% passed, 42/42 |

Sin advertencias nuevas relacionadas con el cambio. Los 42 tests incluyen `KomaEngineFinalPoseSkinningPaletteTests`, `KomaEngineBindPoseVerificationTests`, etc. — ninguno afectado negativamente.

---

## 6. Logs de ejecución y roles aplicados

### Modo NORMAL (`KOMA_ANATOMICAL_VARIANT_DEMO=1`, sin SWAP_LR)

```
[08-177] loaded .../variant_a.bin (frames=194)
[08-177] loaded .../variant_b.bin (frames=194)
[08-177] loaded .../variant_c.bin (frames=194)
[08-177] Anatomical variant demo ACTIVE (KOMA_ANATOMICAL_VARIANT_DEMO=1)
[08-177] Controls: 1=Variant A, 2=Variant B, 3=Variant C, SPACE=pause/resume, R=reset
[08-177] L/R mapping: NORMAL (Left->L_*, Right->R_*)
[08-177] variant=A t=2.009 applied=8/8 diagNonOk=0
[08-177] variant=A t=4.011 applied=8/8 diagNonOk=0
[08-177] Variant B (Anatomical)          <- tecla 2
[08-177] Variant C (Stabilized)          <- tecla 3
[08-177] variant=C t=2.000 applied=8/8 diagNonOk=0
```

### Modo SWAPPED (`KOMA_ANATOMICAL_VARIANT_DEMO=1` + `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1`)

```
[08-177] loaded .../variant_a.bin (frames=194)
[08-177] loaded .../variant_b.bin (frames=194)
[08-177] loaded .../variant_c.bin (frames=194)
[08-177] Anatomical variant demo ACTIVE (KOMA_ANATOMICAL_VARIANT_DEMO=1)
[08-177] Controls: 1=Variant A, 2=Variant B, 3=Variant C, SPACE=pause/resume, R=reset
[08-177] L/R mapping: SWAPPED (Left->R_*, Right->L_*)
[08-177] variant=A t=2.007 applied=8/8 diagNonOk=0
[08-177] variant=A t=4.009 applied=8/8 diagNonOk=0
[08-177] variant=A t=6.025 applied=8/8 diagNonOk=0
```

### Comportamiento por defecto (sin flags)

0 ocurrencias de `[08-177]` — comportamiento idéntico al previo, sin cambios.

**Verificación clave:** En ambos modos se aplican **8/8 roles** cada frame con `diagNonOk=0` (sin roles omitidos, sin matrices no finitas, sin errores del retargeter). Cambiar de modo no altera los datos de entrada ni produce matrices no finitas.

---

## 7. Comparación de frames seleccionados (0, 48, 96, 144)

El diagnóstico offline (`vdiag3`, documento `08-177_Left_Right_Retargeting_Audit.md`) midió los deltas de rotación por rol en estos frames para cada variante. El swap de mappings **no altera los valores de los deltas** (se computan idénticos desde las mismas posiciones de origen); solo cambia qué hueso recibe cada delta:

| Frame | Rol | Semántica | Delta (deg) | Hueso destino NORMAL | Hueso destino SWAPPED |
|---|---|---|---|---|---|
| 0 | Shoulder | Left | ~84° | L UpperArm (físico derecho) | R UpperArm (físico izquierdo) |
| 0 | Shoulder | Right | ~76° | R UpperArm (físico izquierdo) | L UpperArm (físico derecho) |
| 48 | Elbow | Left | ~102° | L Forearm (físico derecho) | R Forearm (físico izquierdo) |
| 48 | Elbow | Right | ~81° | R Forearm (físico izquierdo) | L Forearm (físico derecho) |
| 96 | Knee | Left | ~49° | L Calf (físico derecho) | R Calf (físico izquierdo) |
| 96 | Knee | Right | ~7° | R Calf (físico izquierdo) | L Calf (físico derecho) |
| 144 | Hip | Left | ~87° | L Thigh (físico derecho) | R Thigh (físico izquierdo) |
| 144 | Hip | Right | ~80° | R Thigh (físico izquierdo) | L Thigh (físico derecho) |

Valores aproximados del diagnóstico offline; los grados exactos varían ligeramente por variante (A/B/C). En todos los frames y variantes, el lado semántico del sujeto se dirige al **hueso opuesto** en modo SWAPPED, que físicamente está en el lado correcto del personaje (bind pose invertido).

---

## 8. Resultado de la inspección visual o limitaciones

**No se realizó captura visual automática** (entorno sin herramienta de captura de frames de pantalla ni juicio visual automático). Los datos confirman:

- Ambos modos aplican 8/8 roles sin errores (`diagNonOk=0`).
- No hay matrices no finitas al cambiar de modo.
- Los datos de entrada (BIN) no se alteran.
- El cambio de modo es reversible y determinístico (env var).

**Limitación:** La corrección visual (que los movimientos izquierdos del sujeto queden en el lado físico izquierdo del personaje) no puede confirmarse automáticamente sin una inspección visual interactiva. Requiere ejecutar el demo con `KOMA_ANATOMICAL_VARIANT_DEMO=1` y `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1`, alternar entre modos y observar la malla Yanagi en pantalla en frames 0/48/96/144.

---

## 9. Conclusión

| Aspecto | Resultado |
|---|---|
| Implementación | OK: swap L/R implementado solo en el demo 08-177, detrás de env var independiente |
| Compilación Debug/Release | OK |
| CTest | 42/42 ambos |
| Roles aplicados | 8/8 en ambos modos, en todas las variantes |
| Matrices no finitas | Ninguna (`diagNonOk=0`) |
| Datos de entrada | Sin alteraciones |
| Comportamiento por defecto | Sin cambios (0 ocurrencias sin flag) |
| Corrección visual confirmada | **No verificable automáticamente** — requiere inspección visual interactiva |

**Determinación:** El intercambio de mappings **no altera el resto del pipeline** (retargeter, SemanticPose, Rig, Skinning, shaders, SSBO, bindings, APIs intactos) y es funcionalmente correcto (8/8 roles, sin NaN/Inf, reversible). Si la inspección visual interactiva confirma que los movimientos izquierdos/derechos quedan en el lado físico esperado, el mapping SWAPPED sería el correcto para el asset Yanagi. De lo contrario, el mapping NORMAL se mantiene.

No se realizaron commits. El asset original (FBX) no fue modificado.
