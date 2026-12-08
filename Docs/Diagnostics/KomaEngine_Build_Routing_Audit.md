# Auditoría — Enrutamiento de build/ejecución KomaEngine

**Fecha:** 2026-12-07  
**Tipo:** Auditoría de solo lectura (sin cambios de código/config/build)

## 1. Raíz real / directorio de trabajo

- Directorio de trabajo (OpenCode/sesión): `G:\Repositorios\KomaEngine`
- Git root (`git rev-parse --show-toplevel`): `G:/Repositorios/KomaEngine`
- `git rev-parse --git-common-dir`: `.git` (repo normal, no worktree externo)
- `CMakeLists.txt` principal: `G:\Repositorios\KomaEngine\CMakeLists.txt` (existe)
- No se encontraron otras copias de KomaEngine dentro del repo. (No se realizó búsqueda fuera de `G:\Repositorios\KomaEngine` más allá del propio árbol; ver "comprobación faltante").

## 2. Presets / CMake

### `CMakePresets.json` (raíz repo)
- `windows-debug`: generator Ninja, `binaryDir=${sourceDir}/build/debug`, GCC UCRT64 `G:/msys/ucrt64/bin/gcc.exe` / `g++.exe`, `CMAKE_PREFIX_PATH=G:/msys/ucrt64`.
- `windows-release`: generator Ninja, `binaryDir=${sourceDir}/build/release`, mismos compiladores.
- `CMakeUserPresets.json`: **no existe**.

### Caches (evidencia)

`build/debug/CMakeCache.txt`:
- `CMAKE_HOME_DIRECTORY:INTERNAL=G:/Repositorios/KomaEngine`
- `CMAKE_BINARY_DIR` no aparece como línea `...:...=` en la salida filtrada, pero la ruta del cache es `build/debug/CMakeCache.txt` y el ninja usa rutas relativas a ese bin dir.
- `CMAKE_BUILD_TYPE:STRING=Debug`
- `CMAKE_GENERATOR:INTERNAL=Ninja`
- `CMAKE_CXX_COMPILER:UNINITIALIZED=G:/msys/ucrt64/bin/g++.exe`

`build/release/CMakeCache.txt`:
- `CMAKE_HOME_DIRECTORY:INTERNAL=G:/Repositorios/KomaEngine`
- `CMAKE_BUILD_TYPE:STRING=Release`
- `CMAKE_GENERATOR:INTERNAL=Ninja`
- `CMAKE_CXX_COMPILER:UNINITIALIZED=G:/msys/ucrt64/bin/g++.exe`

`build/CMakeCache.txt` (árbol raíz, **fuera de preset**, sospechoso/legacy):
- `CMAKE_HOME_DIRECTORY:INTERNAL=G:/Repositorios/KomaEngine`
- `CMAKE_BUILD_TYPE:STRING=` (vacío)
- `CMAKE_GENERATOR:INTERNAL=Ninja`
- `CMAKE_CXX_COMPILER:FILEPATH=G:/msys/ucrt64/bin/c++.exe`
- Contiene `build.ninja`/artefactos propios (`build/App/App.exe` antiguo). No corresponde a `windows-debug` ni `windows-release`.

### Ninja (fuente compilada / target)

`build/debug/build.ninja`:
- Compila: `G$:/Repositorios/KomaEngine/Engine/Core/Application.cpp` -> `Engine/CMakeFiles/Engine.dir/Core/Application.cpp.obj`
- Enlaza: `build App/App.exe` (TARGET_FILE `App\App.exe`, relativo al bin dir `build/debug`) desde `Engine/libEngine.a` + `App/CMakeFiles/App.dir/main.cpp.obj`.

`build/release/build.ninja`:
- Compila: `G$:/Repositorios/KomaEngine/Engine/Core/Application.cpp` -> `Engine/CMakeFiles/Engine.dir/Core/Application.cpp.obj`
- Enlaza: `App/App.exe` (relativo a `build/release`).

Conclusión CMake: **los presets debug/release apuntan al código fuente de esta misma raíz** (`G:/Repositorios/KomaEngine`).

## 3. Compilación / ejecución (configuraciones encontradas)

- `.vscode/tasks.json`: **no existe**.
- `.vscode/launch.json`: **no existe**.
- Scripts `.cmd/.bat/.ps1` en repo (fuera de `build/` y `.git/`): **no encontrados**.
- No hay evidencia en repo de un script que redirija a otro ejecutable.

Comandos usados por OpenCode en esta sesión (evidencia de conversación/historial de trabajo, no config del repo):
- Configurar: no se regeneró (no ejecutado en esta tarea).
- Compilar Debug: `cmake --build --preset windows-debug`
- Compilar Release: `cmake --build --preset windows-release`
- Ejecutar (smoke manual): `.\build\debug\App\App.exe` con working dir `G:\Repositorios\KomaEngine` y env `KOMA_YANAGI_DEFORMATION_DEMO=1`.

Comando recomendado al usuario: `.\build\debug\App\App.exe` (mismo).

## 4. Verificación del binario 08-169

### Timestamps (evidencia)
- Fuente: `Engine/Core/Application.cpp` — 2026-12-07 22:31:42 (84706 bytes)
- Obj debug: `build/debug/Engine/CMakeFiles/Engine.dir/Core/Application.cpp.obj` — 2026-12-07 22:32:11
- Obj release: `build/release/Engine/CMakeFiles/Engine.dir/Core/Application.cpp.obj` — 2026-12-07 22:32:37
- Exe debug: `build/debug/App/App.exe` — 2026-12-07 22:32:14 (18699423 bytes)
- Exe release: `build/release/App/App.exe` — 2026-12-07 22:32:38 (1449411 bytes)

=> Los objs/exes debug/release son **posteriores** a la última modificación de `Application.cpp`.

### Contenido del fuente (confirmado)
`Engine/Core/Application.cpp` contiene `[08-169]` (líneas ~8, 1086, 1090, 1099, 1107, 1126... incluyendo `Logger::Info("[08-169] Diagnostic mode ACTIVE");`).

### Marcador en binarios (búsqueda de string, read-only)
- `build/debug/App/App.exe`: contiene `"Diagnostic mode ACTIVE"` = **True**; contiene `"YANAGI DEFORMATION DIAGNOSTIC"` (cadena antigua) = **False**.
- `build/release/App/App.exe`: contiene `"Diagnostic mode ACTIVE"` = **True**.
- `build/App/App.exe` (raíz build legacy): contiene `"Diagnostic mode ACTIVE"` = **False**.
- `build/Tests/App/App.exe`: contiene `"Diagnostic mode ACTIVE"` = **False**.

=> El exe debug/release de preset **sí incorpora** el código nuevo. El exe `build/App/App.exe` es antiguo y **no** lo incorpora.

### Duplicados de `App.exe` encontrados
- `G:\Repositorios\KomaEngine\build\App\App.exe` — 2025-11-15 15:40:20 — 117351 bytes (**STALE/legacy**, no contiene 08-169)
- `G:\Repositorios\KomaEngine\build\debug\App\App.exe` — 2026-12-07 22:32:14 — 18699423 bytes (preset debug, contiene 08-169)
- `G:\Repositorios\KomaEngine\build\release\App\App.exe` — 2026-12-07 22:32:38 — 1449411 bytes (preset release, contiene 08-169)
- `G:\Repositorios\KomaEngine\build\Tests\App\App.exe` — 2025-12-01 10:54:15 — 12035839 bytes (antiguo)
- `G:\Repositorios\KomaEngine\build\tests-release\App\App.exe` — 2025-12-01 10:55:15 — 814228 bytes (antiguo)

## 5. Mapa pedido (evidencia)

`Código editado -> Proyecto CMake -> Directorio build -> Target App -> App.exe ejecutado`

- Código editado: `G:\Repositorios\KomaEngine\Engine\Core\Application.cpp` (contiene `[08-169]`).
- Proyecto CMake: `G:\Repositorios\KomaEngine\CMakeLists.txt` (home dir en caches = `G:/Repositorios/KomaEngine`).
- Directorios build preset: `G:\Repositorios\KomaEngine\build\debug` y `...\build\release` (correctos). Directorio build legacy/confuso: `G:\Repositorios\KomaEngine\build` (raíz, build type vacío, exe antiguo).
- Target App (preset): `build/debug/App/App.exe` y `build/release/App/App.exe`.
- App.exe que *debería* ejecutarse para 08-169: `G:\Repositorios\KomaEngine\build\debug\App\App.exe`.
- App.exe ejecutado por el usuario: **no determinable por evidencia en repo** (no hay launch/task/script). El comando indicado fue `.\build\debug\App\App.exe`.

## 6. Causa raíz

**No hay evidencia de desajuste de enrutamiento CMake/código para los presets debug/release.** El código editado, el CMake home, el ninja, el obj y el exe de `build/debug` y `build/release` coinciden y el exe debug contiene el marcador `[08-169]`.

**Riesgo/hallazgo real de enrutamiento (evidenciado):** existe un árbol build legacy en `G:\Repositorios\KomaEngine\build\` (con su propio `CMakeCache.txt`/`build.ninja`/`App.exe` antiguo sin 08-169). Esto puede causar confusión si se ejecuta `build\App\App.exe` en vez de `build\debug\App\App.exe`, o si se compila contra el árbol equivocado.

**Para el síntoma reportado ("ejecuto build/debug/App/App.exe pero no aparece `[08-169] Diagnostic mode ACTIVE`") la causa raíz NO queda demostrada como routing.** Con la evidencia disponible, el exe correcto contiene el código. Las explicaciones compatibles restantes (no demostradas aquí) son:
1. La variable `KOMA_YANAGI_DEFORMATION_DEMO=1` no llegó al proceso lanzado (sesión/comando distinto) => el bloque no se activa (por diseño). Esto explicaría ausencia total de logs `[08-169]`.
2. El usuario ejecutó accidentalmente otro `App.exe` (p. ej. `build\App\App.exe`) aunque creyera ejecutar el debug.
3. Consola/log no observado (menos probable; Logger va a stdout).

## 7. Comprobación faltante (para cerrar)

- Confirmar en consola la línea `[08-169] KOMA_YANAGI_DEFORMATION_DEMO=1` y `[08-169] Diagnostic mode ACTIVE` al arrancar (si no aparece, la env var no llegó al proceso).
- Confirmar la ruta exacta del exe lanzado (por ejemplo ejecutando desde terminal con ruta completa y/o revisando propiedades del proceso).
- (Opcional) búsqueda fuera del repo por otras copias de `KomaEngine`/`Application.cpp` en `G:\` si se sospecha edición en otra copia; no se realizó en esta auditoría.
