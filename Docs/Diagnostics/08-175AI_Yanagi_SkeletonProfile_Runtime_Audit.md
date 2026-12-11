# 08-175AI — Runtime Audit del SkeletonProfile real de Yanagi (estático)

## Objetivo

Determinar por qué las referencias de los sockets `back` e `hip` no se resuelven correctamente en el `SkeletonProfile` utilizado por la demo Rigid Attachment.

**Nota:** este informe recoge el análisis estático realizado. La confirmación runtime se realizó en 08-175AJ.

## Construcción real del perfil

- `SkeletonProfile` es header-only (`Engine/Rig/SkeletonProfile.hpp`); no existe `SkeletonProfile.cpp`.
- Perfil real de la demo: `Engine/Core/Application.cpp` (demo 08-175Y), `KomaEngine::Rig::SkeletonProfile profile{"YanagiSockets08-175Y"};`.
- Los sockets se construyen dinámicamente desde el árbol real del modelo (`buildPath`/`findExact`), y se registran con `AddBoneRef` + `AddSocket`. `RootPelvis` se registra con `AddSemanticAssociation(..., Center, ...)`.
- La demo ya incluye `checkSocket` que valida `FindSocket` / `ResolveSocketBoneRef` / `ResolveSocketBoneRefNodeIndex` / `EvaluateSocketGlobalTransform`.

## Hallazgos estáticos

- `hand.right`: referencia por `BoneRef` (ruta dinámica al nodo `Bip001 R Hand`).
- `back`: referencia por `BoneRef` (ruta dinámica a `Bip001 Spine2`).
- `hip`: referencia semántica `RootPelvis/Center` + `BoneRef` de respaldo; asociación registrada.
- Las hipótesis iniciales de 08-175AH (path mismatch / asociación semántica ausente) **no se sostienen** en la demo 08-175Y por construcción (rutas dinámicas + asociación presente).

## Resultado runtime (ver 08-175AJ)

La ejecución real (`KOMA_RIGID_ATTACHMENT_DEMO=1`) confirmó que los 3 sockets resuelven al nodo correcto (`hip=11 Pelvis`, `back=55 Spine2`, `hand.right=59 R Hand`) y `eval=OK`. El desplazamiento visual de `back/hip` no se debe a resolución, sino a los globals bind-pose de esos nodos (ver `Docs/Diagnostics/08-175AJ_Runtime_Transform_Audit.md`).

## Estado

- No se implementaron correcciones.
- No se declaró 08-175 completada.
- Sin commits.
