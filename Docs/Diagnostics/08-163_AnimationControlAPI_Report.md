# 08-163 — API pública de control de animación y eventos

**Fecha:** 2026-12-07  
**Tipo:** Implementación (header-only, pure)  
**Estado:** completada (criterios verificados)

## 1. Auditoría inicial

### 07-057 AnimationPlayer (`Engine/Animation/AnimationPlayer.hpp`)
- API: `SetClip`, `Play`, `Pause`, `Stop`, `Update(dt)`, `SetTime`, `SetLoop/IsLooping`, `GetTime/GetDuration/GetSpeed`, `IsPlaying/IsPaused`.
- Semántica: `Play()` inicia desde 0 si estaba detenido/finished; reanuda si estaba pausado. `Stop()` resetea tiempo a 0. `Pause()` solo si playing.
- Tiempo: segundos (double interno, float en API). `Update` avanza por `deltaTime*speed`; si no loop clampa a duración y pasa a Finished.
- Límites: clip inválido (null/Duration<=0/TicksPerSecond inválida/sin tracks) => no reproducible. `SetTime` clamp a [0,duration].
- No expone "stopped" directo; se deriva.

### 07-059 AnimationStateMachine (`Engine/Animation/AnimationStateMachine.hpp`)
- Estados: `Idle/Walk/Run` (enum). `SetClip`, `SetState`, `BeginTransition`, `Update`, `Pause`, `GetPose/GetPlayer/GetCurrentState`.
- Selección: `SetState` (inmediato) o `BeginTransition` (blend temporal). `SetState` retornaba temprano si el estado ya era el actual (sin reiniciar si estaba detenido) — limitación detectada.
- Exponía `Pause()` pero no `Resume/Stop/SetTime/GetTime/GetDuration/IsPlaying/IsPaused`.

### 07-062 MobilityController (`Engine/Animation/MobilityController.hpp`)
- Entradas por nombre con `Weight/Layer/Enabled/Mode/Mask`. `SetWeight/GetEntries`, evaluación a pose semántica. Sin capa "runtime playback" propia (mezcla por evaluación).

### 08-162 (capas/máscaras)
- Integrado en MobilityController (`SetMode/SetMask/SetLayer*`); el controller de 08-163 delega peso de capa al MobilityController existente.

### Faltaba
- API de alto nivel unificada (clip/estado/tiempo/peso/eventos).
- Eventos temporales con detección por cruce.
- Resume/Stop/SetTime/GetTime/IsPlaying/IsPaused en StateMachine.

## 2. Arquitectura

- `Engine/Animation/CharacterAnimationController.hpp` (nuevo): fachada de alto nivel. No reimplementa player/SM/blending.
- `Engine/Animation/AnimationStateMachine.hpp` (mínimo): se añadieron `Resume/Stop/SetTime/GetTime/GetDuration/IsPlaying/IsPaused` y fix seguro de `SetState` para (re)iniciar el estado actual cuando está detenido/finished (no reinicia si está pausado ni durante transición).
- No se creó otro reproductor ni se duplicó la state machine. MobilityController se reutiliza por delegación.

## 3. API pública (CharacterAnimationController)

- Binding: `BindPlayer(AnimationPlayer*)`, `BindStateMachine(AnimationStateMachine*)`, `BindMobilityController(MobilityController*)`.
- Reproducción: `PlayClip(const AnimationClip*)` / alias `Play(clip)`, `PlayState(AnimationState)`, `BeginTransition(state, duration)`.
- Control: `Pause()`, `Resume()`, `Stop()`, `Seek(float)` / alias `SetTime(float)`.
- Consulta: `GetCurrentTime()`, `GetDuration()`, `IsPlaying()`, `IsPaused()`, `IsStopped()`.
- Capas (delegación MobilityController): `SetLayerWeight(name, weight)`, `GetLayerWeight(name)`.
- Eventos: `AddEvent(AnimationEvent)`, `RemoveEvent(id)`, `ClearEvents()`, `GetEvents()`, `SetEventCallback(cb)`, `ClearEventCallback()`, alias `RegisterAnimationEvent` / `OnAnimationEvent`.
- Actualización: `Update(deltaTimeSeconds)` (única ruta de avance).

## 4. Integración

- **Player**: `SetClip+Play/Play/Pause/Stop/SetTime/Update` delegados directamente.
- **StateMachine**: `SetState/BeginTransition/Pause/Resume/Stop/SetTime/Update` delegados a SM (sin duplicar lógica).
- **MobilityController**: `SetLayerWeight/GetLayerWeight` delegados; sin acoplar blending interno.
- **Blender/Eventos 08-162**: no se mezclaron; los eventos son de playback, las capas siguen en MobilityController.

## 5. Eventos

- Estructura: `AnimationEvent { Id, TimeSeconds, Payload, Enabled }`. Notificación: `AnimationEventNotification { EventId, Payload, EventTimeSeconds, CurrentTimeSeconds, ClipName, StateName }`.
- Detección por cruce de intervalo (no igualdad exacta): dispara cuando `t` cae en `(prev, next]` durante `Update()`.
- Dispara una sola vez por cruce válido; no se repite mientras el tiempo permanece pasado la marca.
- `Pause()` no dispara; `Resume()` continúa desde el tiempo actual.
- `Seek/SetTime()` reposiciona sin disparar eventos intermedios y resetea estado de disparo (política documentada) para permitir futuros cruces.
- `Play/PlayClip/PlayState/Stop` resetean estado de disparo.
- Loop: al wrap (`prev > next`) se evalúa `(prev, duration]` y luego `[0, next]` en el nuevo ciclo (flags reseteados en wrap).

## 6. Pruebas

`Tests/Pure/Animation/character_animation_controller_test.cpp` (`KomaEngineCharacterAnimationControllerTests`, enlaza Engine).

- A: reproducción avanza tiempo.
- B: pausa mantiene tiempo.
- C: resume continúa.
- D: seek reposiciona y no dispara eventos intermedios; luego cruce post-seek dispara.
- E: duración (válida/inválida).
- F: `SetLayerWeight/GetLayerWeight` delega a MobilityController; rechaza inválidos.
- G: evento dispara una vez al cruzar (tolerancia de frame).
- H: múltiples eventos y mismo instante (orden determinista por tiempo+índice).
- I: pausa impide evento, resume permite.
- J: determinismo.
- K: stop resetea y permite replay.
- L: modo StateMachine (PlayState/Pause/Resume/Seek/Duration).
- M: no duplicación / re-disparo tras seek+cruce.

Resultado: **56/56 PASS** (Debug y Release).

## 7. Resultados compilación/tests

- Build Debug (`windows-debug`): OK.
- Build Release (`windows-release`): OK.
- CTest Debug: **30/30 PASS**.
- CTest Release: **30/30 PASS**.
- No se ejecutó App (no requerido).

## 8. Limitaciones

- Un controller controla una fuente activa a la vez (player o state machine) + un MobilityController opcional para pesos de capa.
- La detección de eventos depende de que el avance se haga vía `CharacterAnimationController::Update()` (una sola ruta). Mutar el player/SM por fuera puede desincronizar el estado de eventos.
- `IsStopped()` es derivado (no hay estado explícito stopped en AnimationPlayer).
- Eventos en transición de StateMachine: se evalúan contra el tiempo del player actual del SM (tiempo reportado por SM), no contra una línea de tiempo de blend separada.
- No hay scheduling por frame-index ni persistencia de eventos.
