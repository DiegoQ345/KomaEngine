# WHAM — Evaluación 08-139

## Estado

**No ejecutado sobre el vídeo de referencia.**

## Investigación realizada

- Repositorio oficial: https://github.com/yohanshin/WHAM
- Paper: Shin et al., "WHAM: Reconstructing World-grounded Humans with Accurate 3D Motion", CVPR 2024.
- Licencia código: MIT (Soyong Shin, 2023).
- README revisado vía raw GitHub el 2026-12-03.

## Requisitos/dependencias (documentados)

- Registro SMPL y SMPLify para descargar body models.
- `bash fetch_demo_data.sh` descarga dependencias/modelos/demo.
- PyTorch; ViTPose para 2D keypoints; DPVO/DROID-SLAM para cámara/SLAM.
- Demo: `python demo.py --video ... --visualize`; opción `--estimate_local_only`; opción `--run_smplify`.
- Soporta checkpoints preentrenados (ej. `wham_vit_w_3dpw.pth.tar`).

## Intento real en este equipo

- No se creó entorno ni se instaló WHAM. Bloqueado antes de instalación por requisitos SMPL/SMPLify y complejidad de dependencias (SLAM/CUDA).
- No se ejecutó sobre el vídeo de referencia.

## Bloqueos

1. **SMPL/SMPLify**: registro obligatorio; no descargable automáticamente sin credenciales/aceptación.
2. **Dependencias pesadas**: DPVO/DROID-SLAM/ViTPose/PyTorch; instalación compleja, especialmente en Windows.
3. **Hardware**: viabilidad en RTX 2060 6GB no verificada; SLAM+modelo puede ser exigente.

## Compatibilidad MotionIO (estimación, no medida)

- Entrada: vídeo -> backend WHAM.
- Intermedio: salida WHAM (pkl/npz según pipeline) con pose global/local.
- Adapter: convertir SMPL/root/world trajectory a `MotionClip`.
- Convertible: timestamps, root position/rotation (world/local según modo), joints/rotaciones SMPL con conversión.
- Pérdida: mesh, shape, contactos, cámara SLAM, refinamiento.
- Pendiente: licencia SMPL, instalación reproducible, convención ejes/unidades, separación local vs world-grounded en contrato MotionIO.
