# 08-158 — Investigación: activación/visibilidad de la demo Leg IK en Debug y Release

**Fecha:** 2026-12-07  
**Tipo:** Investigación (sin cambios de código/configuración)  
**Alcance:** determinar por qué la demo Leg IK se ve al lanzar desde OpenCode y no al ejecutar "normalmente" Debug/Release.

## 1. Resumen del problema

La demo visual de Leg IK (08-158) se mostró al iniciarla desde OpenCode, pero el usuario reporta que no aparece al ejecutar normalmente las configuraciones Debug y Release.

**Conclusión (causa raíz demostrable):** la demo está gated por la presencia de la variable de entorno `KOMA_LEG_IK_DEMO` (`std::getenv("KOMA_LEG_IK_DEMO") != nullptr`). OpenCode la lanzó con esa variable definida; un lanzamiento normal (doble clic / ejecución directa sin env var configurada) no la define, por lo que la demo queda desactivada. No hay diferencia Debug/Release en el código de activación.

## 2. Reconstrucción del lanzamiento desde OpenCode (comprobado)

Evidencia tomada de la sesión (comandos ejecutados / logs generados):

- **Ejecutable:** `G:\Repositorios\KomaEngine\build\debug\App\App.exe` (Debug).
- **Directorio de trabajo (cwd):** `G:\Repositorios\KomaEngine` (repo root).
- **Variable de entorno:** `KOMA_LEG_IK_DEMO=1` (además `PATH` incluía `G:\msys\ucrt64\bin`).
- **Comando (PowerShell, lanzamiento):**
  - `$env:KOMA_LEG_IK_DEMO='1'; $env:PATH = "G:\msys\ucrt64\bin;" + $env:PATH; Start-Process -FilePath "G:\Repositorios\KomaEngine\build\debug\App\App.exe" -WorkingDirectory "G:\Repositorios\KomaEngine" -RedirectStandardOutput "G:\Repositorios\KomaEngine\build\debug\legik_demo.out.log" -RedirectStandardError "G:\Repositorios\KomaEngine\build\debug\legik_demo.err.log"`
- **Resultado observado (logs reales):** App en ejecución (PID 16380) y demo activa:
  - `[INFO] Application.cpp:1053 - 08-158 LegIK demo: ACTIVE (KOMA_LEG_IK_DEMO=1). Controls: Space play/pause, Down reset`
  - `[INFO] Application.cpp:1054 - 08-158 LegIK demo: plane y=0, step height=0.15m at x>=1.0 (visible). Procedural walk.`
  - muestras: `Lerr=0.000000 Rerr=0.000000 pelvisDY=0.000000 ... groundL/R=0.000000` y también `groundL/R=0.150000` (plano y escalón).

No se inventan otros lanzamientos.

## 3. Auditoría de código (hechos)

### 3.1 Activación de la demo (`Engine/Core/Application.cpp`)
- Inicialización (líneas ~1045-1056 del archivo actual):
  - `const bool legIkDemoEnabledEnv = (std::getenv("KOMA_LEG_IK_DEMO") != nullptr);`
  - `bool legIkDemoActive = legIkDemoEnabledEnv;`
  - Si activa: log `"08-158 LegIK demo: ACTIVE (KOMA_LEG_IK_DEMO=1)..."` y `"plane y=0, step height=0.15m..."`.
- Controles (runtime): `Space` pausa/reanuda, `Down` reset (solo si demo activa). No hay otra tecla de activación.
- Update/dibujo: se dibuja cuando `legIkDemoActive && legIkDemoLinesReady`; avanza tiempo cuando `legIkDemoActive && legIkDemoPlay`.
- **No hay** `#ifdef`, `NDEBUG`, `#if DEBUG`, ni condición por configuración de build alrededor de la demo. La única condición es el env var.

### 3.2 Punto de entrada / escena
- `App/main.cpp`: crea `Application` y llama `app.Run()` (sin leer env vars ni args).
- La escena principal (Yanagi + cubos + suelo) se inicializa siempre; la demo Leg IK es un overlay/debug procedural adicional dentro del mismo loop, no una escena separada.
- Posición/rotación de cámara inicial fija en código (`camera.SetPosition(-0.19,0.5,-0.3)`, rot `(-9,0,0)`).

### 3.3 Resolución de assets (descarta cwd como causa)
- `Engine/Core/AssetPaths.cpp`: `ResolveAssetsPath()` busca `Assets/` subiendo desde `ExecutablePath().parent_path()` (no desde el cwd). Por tanto el directorio de trabajo no debería impedir cargar assets ni activar la demo.

## 4. Auditoría de lanzamientos normales / configuración

- `CMakePresets.json`: define `windows-debug` (`build/debug`) y `windows-release` (`build/release`), ambos Ninja/MSYS2 UCRT64. **No define variables de entorno de ejecución.**
- `.vscode/launch.json`: **no existe**.
- `.vscode/tasks.json`: **no existe**.
- No se encontraron scripts de lanzamiento que establezcan `KOMA_LEG_IK_DEMO`.

**Ejecutables (por convención de build del proyecto):**
- Debug: `build/debug/App/App.exe` (confirmado existente y ejecutado).
- Release: `build/release/App/App.exe` (Release compiló OK en esta sesión; no se ejecutó).

## 5. Comparación de configuraciones

| Campo | Lanzamiento OpenCode (comprobado) | Lanzamiento normal Debug (esperado típico) | Lanzamiento normal Release (esperado típico) |
|---|---|---|---|
| Configuración | Debug | Debug | Release |
| Ejecutable | `build/debug/App/App.exe` | `build/debug/App/App.exe` (esperado) | `build/release/App/App.exe` (esperado) |
| Directorio de trabajo | `G:\Repositorios\KomaEngine` (repo root) | variable (doble clic => carpeta del exe; IDE => según config) | variable |
| Variable de entorno `KOMA_LEG_IK_DEMO` | **=1 (definida)** | **no definida (normalmente)** | **no definida (normalmente)** |
| Modo demo seleccionado | activo (`legIkDemoActive=true`) | inactivo (`false`) | inactivo (`false`) |
| Condición de compilación relevante | ninguna (solo env var) | ninguna | ninguna |
| Resultado esperado | demo visible + logs 08-158 | demo NO visible (env var ausente) | demo NO visible (env var ausente) |
| Resultado observado | **Demo activa, logs OK** (comprobado) | No verificada visualmente en esta investigación; pero código implica desactivada sin env var | No verificada visualmente; código implica desactivada sin env var |

Nota: "normalmente" aquí se refiere a ejecutar sin configurar la env var; no hay launch.json que la configure.

## 6. Evidencias / comandos

- Inspección: `Engine/Core/Application.cpp` (gating `KOMA_LEG_IK_DEMO`), `App/main.cpp`, `Engine/Core/AssetPaths.*`, `CMakePresets.json`, ausencia de `.vscode/launch.json` y `.vscode/tasks.json`.
- Ejecución OpenCode (comprobada): Start-Process con `KOMA_LEG_IK_DEMO=1`, cwd repo root, exe Debug; logs en `build/debug/legik_demo.out.log` con líneas `08-158 LegIK demo: ACTIVE...` y métricas por segundo.
- Build Release compilado en sesión (mismo código fuente): confirma que la lógica no está excluida por config.

No se realizaron ejecuciones duplicadas simultáneas (se verificó/killeó App antes; quedó una instancia controlada).

## 7. Causa raíz

**Determinada (alta confianza):** ausencia de la variable de entorno `KOMA_LEG_IK_DEMO` en los lanzamientos normales.

- La demo solo se activa si `std::getenv("KOMA_LEG_IK_DEMO") != nullptr` (valor no importa, solo presencia).
- OpenCode la definió explícitamente; los lanzamientos normales no.
- No hay evidencia de diferencia Debug vs Release en la activación (mismo código, sin `#ifdef`).

**Hipótesis secundarias (no necesarias):** si el usuario lanzó por doble clic desde `build/debug/App/`, el cwd sería la carpeta del exe, pero `AssetPaths` resuelve assets desde la ruta del ejecutable (subiendo hasta `Assets/`), por lo que esto no explica por sí mismo la ausencia de la demo (aunque podría afectar otros flujos si existieran dependencias de cwd; no se observó aquí).

## 8. Solución recomendada (NO implementada)

Para ejecución consistente (elegir una, según se quiera que sea temporal o permanente; requiere autorización):
1. **Lanzamiento (mínimo, sin tocar código):** crear `.vscode/launch.json` / tareas o script con `KOMA_LEG_IK_DEMO=1` y cwd=`${workspaceFolder}` para Debug y Release.
2. **Código (si se quiere por defecto visible):** añadir fallback (p.ej. activar también por args/tecla dedicada/flag de build) — pero esto cambia comportamiento; el prompt actual de la demo no lo pedía.
3. **Documentar** el comando de ejecución (env var + cwd + exe) en un README/nota de la demo.

Recomendación práctica para validar ahora: lanzar el exe con `KOMA_LEG_IK_DEMO=1` (como hizo OpenCode) tanto para `build/debug/App/App.exe` como `build/release/App/App.exe`.

## 9. Validaciones pendientes

- Validación visual por el usuario de la demo (la app quedó abierta en Debug durante la sesión).
- Ejecutar **Release** con `KOMA_LEG_IK_DEMO=1` y confirmar que la demo aparece igual (código compilado en Release; no se hizo smoke visual/log de Release).
- Confirmar el método "normal" exacto que usa el usuario (doble clic / VS / terminal) para cerrar el bucle con su caso concreto.

## 10. Respuesta directa

- **Qué configuración activa la demo:** cualquier ejecución (Debug o Release) donde la variable de entorno `KOMA_LEG_IK_DEMO` esté definida en el proceso (ej. `=1`).
- **Qué hace falta para consistencia en Debug y Release:** asegurar que ambos lanzamientos establezcan `KOMA_LEG_IK_DEMO=1` (via launch config/script/entorno de sesión) y preferiblemente usen cwd del repo; alternativamente cambiar el mecanismo de activación en código (requiere autorización, no hecho).

## 11. Lanzadores creados (implementación posterior, 2026-12-07)

**Archivos creados (solo scripts, sin cambios de producción):**
- `Tools/RunLegIKDemoDebug.cmd`
- `Tools/RunLegIKDemoRelease.cmd`

**Funcionamiento de cada script:**
- Resuelve la raíz del repo desde la ubicación del script (`%~dp0..`), independiente del cwd de invocación.
- Verifica existencia del exe (`build/debug/App/App.exe` o `build/release/App/App.exe`); si falta, mensaje claro y exit 1.
- Detecta instancia existente de `App.exe` (`tasklist` + `find`); si existe, informa y sale (exit 2) **sin cerrar procesos**.
- Establece `KOMA_LEG_IK_DEMO=1` en el proceso del script (se hereda al proceso hijo); no persiste en la sesión del usuario.
- Lanza con `start "" /D "<repo_root>" "<exe>"` (cwd = raíz del repo) para que la App quede abierta independientemente de la terminal.
- Mensajes claros de éxito/error.

**Validación realizada:**
- Inspección de rutas/scripts: OK.
- Invocación desde directorio distinto a la raíz (`C:\Users\Diego\AppData\Local\Temp\opencode`): OK para ambos scripts (salida exit 0, mensaje de lanzamiento).
- Detección de duplicado: OK (con App corriendo, ambos/Debug reportó "already running" y exit 2; no cerró el proceso).
- Variable de entorno aplicada al proceso hijo: OK (logs muestran `LegIK demo: ACTIVE (KOMA_LEG_IK_DEMO=1)`). No persiste en sesión del usuario (scope de `set` en proceso cmd del script).
- **Debug:** lanzado, log verificado (`LegIK demo: ACTIVE`, `Lerr=0.000000 Rerr=0.000000 pelvisDY=0.000000`, soporte alternado, `groundL/R=0.150000` observado en escalón). Instancia de prueba cerrada y terminación confirmada.
- **Release:** lanzado, log verificado (mismo mensaje ACTIVE y métricas de contacto; `groundL/R=0.150000` observado). Instancia de prueba cerrada y terminación confirmada.
- Ambos usan misma configuración de escena (mismo binario lógico de demo, env var + código existente).

**Nota:** durante la validación se corrigió un bug menor en los scripts (paréntesis en un `echo` dentro de bloque `if` rompía `cmd`); corregido en ambos scripts.

**Validación visual:** PENDIENTE (inspección manual del usuario). No se afirma validación visual.
