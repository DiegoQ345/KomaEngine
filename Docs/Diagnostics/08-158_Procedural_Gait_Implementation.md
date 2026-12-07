# 08-158 — Implementación: mejora demo locomoción procedural (Leg IK)

**Fecha:** 2026-12-07  
**Tipo:** Implementación en demo (sin cambios en solvers genéricos)  
**Estado:** técnica parcial (visual manual pendiente)

## 1. Archivos modificados
- `Engine/Core/Application.cpp` (único archivo de código modificado; bloque demo `KOMA_LEG_IK_DEMO`).

Archivos consultados/reutilizados (sin modificar):
- `Engine/Animation/LegIK.hpp`
- `Engine/Animation/TwoBoneIKSolver.hpp`
- `Tools/RunLegIKDemoDebug.cmd`
- `Tools/RunLegIKDemoRelease.cmd`

No se modificaron: `TwoBoneIKSolver`, `LegIK` (API/contrato), `SemanticPose`, `SemanticConstraints`, CMake/presets, roadmap. Sin commits.

## 2. Representación visual del pie
- Se añadió geometría debug simple (wire box) con dimensiones constantes configurables:
  - `footLength=0.20`, `footWidth=0.09`, `footHeight=0.04` (m).
- El pie se deriva de tobillo/planta mediante `ankleToPlantOffset = (0, -footHeight*0.5, 0)` (planta bajo tobillo).
- Marcador de tobillo se mantiene distinguible (`addMarker` azul claro) y se añade marcador de dirección de punta (línea forward +X).
- Stance: pitch 0 (pie plano, coherente con contacto).
- Swing: pitch visual pequeño configurable (`footSwingPitchRad=0.18*sin(u*pi)`) sin cambiar dimensiones.
- La posición plantar usada para contacto/diagnóstico es `SolvedAnklePos + ankleToPlantOffset`.

## 3. IK durante swing
- Stance: se conserva el flujo existente (`SolveTwoLegGroundIK` con contacto explícito).
- Swing: `LegIK` sigue sin imponer contacto (no se cambió su contrato). La demo resuelve la pierna en swing con `KomaEngine::Animation::SolveTwoBoneIK` directamente (reutilización del solver existente), usando target de tobillo de la trayectoria swing.
- Se usan longitudes normalizadas constantes (referencia canónica) para entrada al solver en stance/swing, preservando longitudes de muslo/pierna.
- Si el objetivo excede alcance, se usa el comportamiento ya soportado por el solver (clamp/reach result).

## 4. Pelvis
- Base configurable: `hipCenterBase = base + (-0.4 + walkX, 0.95, 0)`.
- Movimiento procedural suave configurable (`pelvisMotionEnabled`):
  - bob vertical: `pelvisBobAmp=0.015 * sin(2*pi*phase)`
  - sway lateral: `pelvisSwayAmp=0.01 * sin(2*pi*phase)`
- Se aplica una sola vez a ambas caderas antes de resolver piernas; `PelvisDeltaY` de `LegIK` se aplica después por el solver/resultado (sin duplicación manual).
- Desactivable poniendo `pelvisMotionEnabled=false` para comparar con referencia fija.

## 5. Diagnósticos añadidos
Log por segundo (por pierna) incluye:
- fase (`Stance/Swing`), `phase`, `hipY/kneeY/ankleY/plantY`
- `ground` bajo planta, `targetSurf`, `clearance`, `penetrationDepth`
- `upperLen/lowerLen`, `refU/refL`, `errU/errL` (error absoluto por segmento)
- `contact`, `solved`, `reachable`, `contactErr`
- global: `pelvisDY`, `pelvisBob`, `pelvisSway`, máximos acumulados (`maxSwingPen*`, `maxStancePen*`, `maxSwingH_*`, `maxErrU_*`, `maxErrL_*`).

## 6. Build / tests (Debug/Release)

### Build
- Debug (`cmake --build --preset windows-debug`): OK.
- Release (`cmake --build --preset windows-release`): OK.

### Pruebas automatizadas
- `KomaEngineLegIKTests` Debug: **100/100 PASS**.
- `KomaEngineLegIKTests` Release: **100/100 PASS**.
- CTest Debug: **25/25 PASS** (2.60s).
- CTest Release: **25/25 PASS** (2.11s).

## 7. Validación visual (launchers)

### Preparación
- Comprobado que no había `App.exe` en ejecución antes de lanzar.
- Logs de prueba previos limpiados.

### Debug
- Lanzado con launcher existente: `Tools/RunLegIKDemoDebug.cmd`.
- Ejecutable: `G:\Repositorios\KomaEngine\build\debug\App\App.exe` (cwd repo root, `KOMA_LEG_IK_DEMO=1` por launcher).
- Estado: **ventana dejada abierta para inspección visual manual del usuario** (no cerrada por esta ejecución).

### Release
- **Pendiente** en esta pasada porque no se debe iniciar otra instancia simultánea mientras Debug está abierto para inspección.
- Debe ejecutarse después de cerrar Debug: `Tools/RunLegIKDemoRelease.cmd` (ejecutable `G:\Repositorios\KomaEngine\build\release\App\App.exe`).

## 8. Smoke numérico capturado (Debug, ejecución controlada previa)
Log: `build/debug/legik_demo_impl_smoke.out.log` (ejecución controlada, proceso terminado). Muestras t~1s a t~5s:
- `maxErrU_L/R=0.000000`, `maxErrL_L/R=0.000000` (longitudes constantes).
- `maxSwingPenL/R=0.000000`, `maxStancePenL/R=0.000000`.
- Pelvis activa: `pelvisBob/pelvisSway` no nulos (ej. t=5.078 bob=0.014904 sway=0.009936), `pelvisDY=0.000000`.

## 9. Limitaciones conocidas
- La pelvis es procedural simple (bob/sway senoidal), no modelo biomecánico completo.
- Pitch de pie en swing es cue visual simple; no hay foot locking/planting avanzado.
- No se modificó `LegIK` para resolver swing internamente; la demo orquesta swing IK con `TwoBoneIKSolver` (decisión de aislamiento).
- Validación visual manual del usuario: **pendiente** (Debug dejado abierto; Release pendiente tras cerrar Debug).

## 10. Criterios de aceptación
1. Representación visible del pie con dimensiones constantes: **Sí (código)** / visual manual pendiente.
2. IK en stance y swing: **Sí** (stance por `LegIK`, swing por `TwoBoneIKSolver`).
3. Longitudes constantes dentro de tolerancia: **Sí en smoke/log (err 0.000000)**.
4. Rodilla estable: **parcialmente evidenciado por IK + logs**; visual manual pendiente.
5. Pelvis suave configurable sin romper contacto: **Sí en smoke/log**; visual manual pendiente.
6. Diagnósticos distinguen geométrico/visual/contacto/trayectoria: **Sí**.
7. Debug/Release compilan: **Sí**.
8. Tests automatizadas pasan: **Sí** (LegIK 100/100, CTest 25/25 Debug+Release).
9. Pruebas visuales en ambas configs: **parcial** (Debug lanzado y abierto; Release pendiente tras cierre de Debug).
