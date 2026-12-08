# 08-166 — Distribución de twist (forearm/thigh)

**Fecha:** 2026-12-07  
**Tipo:** Implementación (header-only, pure) + pruebas  
**Estado:** completada (criterios verificados por pruebas puras)

## 1. Auditoría

### Perfil / 08-133 (`Engine/Rig/DeformationChain.hpp`, `Engine/Rig/SkeletonProfile.hpp`, `Engine/Rig/AuxiliaryBone.hpp`)
- `DeformationChain` existe: `MainBones` ordenados + `Segments` (Start/End) con `AuxiliaryBoneWeight { Bone, Type(Twist|Corrective), Weight }`.
- El perfil valida: continuidad descendiente estricta, auxiliares Twist/Corrective con clasificación explícita compatible, auxiliares en path directo Start<aux<End, sin duplicados, pesos finitos [0,1], suma == 1 (tolerancia 1e-4) cuando hay auxiliares. No normaliza silenciosamente.
- Hay pesos en el perfil (no faltan). 
- **Carencia detectada:** no existe campo de eje longitudinal por segmento/hueso en perfil/chain. Tampoco convención explícita guardada. Se resolvió con convención derivada de geometría de referencia (ver §2), sin añadir campos incompatibles.

### Aplicador / convención actual
- `SemanticPoseApplier` aplicaba delta completo al nodo resuelto (`Qresult = Qref * Qdelta`, local, post-multiply). No distribuía twist.
- `DeformableRigPose` preserva jerarquía completa y globals por composición (08-164/165).
- Rotaciones semánticas en espacio local del hueso (delta local). TRS `T*R*S`.

## 2. Convención de eje y espacio

- **Espacio:** local del hueso (mismo espacio que `Qdelta`), coherente con `Qref * Qdelta`.
- **Eje longitudinal (segmento):** dirección normalizada desde el nodo Start hacia el nodo End en el espacio local de referencia del Start, obtenida componiendo transforms locales de referencia a lo largo del path Start->...->End (`endPositionInStartLocal`). Derivado del rig (no hardcodeado, no nombre de hueso).
- **Eje longitudinal (twist bone):** dirección al End del segmento en el espacio local de referencia del propio twist bone (misma regla de path). Si no se puede determinar, se reporta y se omite ese aux (sin inventar eje).
- Sin campo nuevo en perfil (extensión mínima = ninguna en datos; comportamiento por configuración existente de chains/weights).

## 3. Fórmula swing-twist

Para `q = normalize(Qdelta)` y eje unitario `a` (local):
- `v = (x,y,z)`, `p = dot(v,a)*a`
- `twist = normalize((w, p.x,p.y,p.z))` (misma hemisferio que q)
- `swing = normalize(q * inverse(twist))`
- Se cumple `swing * twist = q` (twist axial, swing resto).
- Ángulo twist con signo: `angle = 2*atan2(dot(v_t,a), w_t)`.
- Reparto: `angle_i = angle * weight_i`. `sum(weight_i)=1` (validado; si inválido => no distribuye y deja twist completo en main).

## 4. Aplicación

- Nuevo: `Engine/Animation/TwistDistribution.hpp`.
- `SemanticPoseApplier` (`Engine/Animation/SemanticPoseApplier.hpp`): segundo pase (opción `EnableTwistDistribution=true` por defecto).
  - Si el nodo resuelto es StartBone de un segmento con auxiliares Twist: descompone delta, reemplaza main por `Qref_main * swing` (sin twist) y aplica a cada twist aux `Qref_aux * twist_i` (rotación axial por su propio eje local).
  - Si no hay twist bones / no configurado: sin cambios (twist completo en main).
  - Si pesos inválidos / eje no resoluble / refs inválidas: diagnostic, fallback seguro (no distribuye ese segmento).
  - No muta ReferencePose/Model/SkeletonProfile/SemanticPose. No índices GPU. No nombres hardcodeados.

## 5. Comportamiento con/sin twist bones

- **Con twist bones (pesos suman 1):** main bone = swing solamente; twist repartido por pesos entre twist bones. Suma de ángulos distribuidos = ángulo twist total.
- **Sin twist bones:** comportamiento anterior intacto.
- **Desactivado (`EnableTwistDistribution=false`):** comportamiento anterior intacto.

## 6. Pruebas

`Tests/Pure/Animation/twist_distribution_test.cpp` (`KomaEngineTwistDistributionTests`).

- A: antebrazo, rotación axial 90° en eje del segmento, 2 twist bones pesos 0.6/0.4 => 54°/36°, main ~0°, suma 90°.
- B: muslo (cadena independiente) 60° => distribución correcta e independiente.
- C: sin twist bones => 90° completo en main, sin pérdida/duplicación.
- D: swing+twist (45° axial + 30° bend): solo twist distribuido; main conserva swing (~0 axial restante) y global de end-effector cercano al resultado sin distribución.
- E: pesos (válido con 0; suma inválida => fallback a main; rechazo/diagnostic por config inválida).
- F: jerarquía (huesos intermedios/locales preservados, cadenas no relacionadas intactas, composición global manual coincide).
- G: no mutación + determinismo.
- H: opción desactivada mantiene comportamiento previo.

Resultado: **34/34 PASS** (Debug y Release).

## 7. Builds / CTest

- Build Debug (`windows-debug`): OK.
- Build Release (`windows-release`): OK.
- `KomaEngineSemanticPoseApplierTests` (regresión): PASS Debug/Release.
- CTest Debug: **32/32 PASS**.
- CTest Release: **32/32 PASS**.

## 8. Archivos modificados

- Nuevo: `Engine/Animation/TwistDistribution.hpp`
- Modificado: `Engine/Animation/SemanticPoseApplier.hpp` (opción + pase de distribución)
- Nuevo: `Tests/Pure/Animation/twist_distribution_test.cpp`
- Modificado: `Tests/CMakeLists.txt` (registro test)
- Nuevo: `Docs/Diagnostics/08-166_TwistDistribution_Report.md`

## 9. Limitaciones

- El eje longitudinal se deriva de geometría de referencia (posición End en local de Start). Si el segmento es degenerado (posición cero/no resoluble), no se distribuye (fallback seguro).
- Distribución aplicada cuando el nodo resuelto coincide con `StartBone` de un segmento. No hay mapeo explícito rol->segmento en perfil.
- No se maneja un caso exótico donde un twist bone sea además objetivo de un rol semántico animado en la misma pose (el pase de twist puede sobrescribir su delta de rol); no observado en el alcance.
- Pesos no se normalizan silenciosamente; suma inválida => fallback + diagnostic.
- Sin GPU skinning / deformación de vértices / renderer.
