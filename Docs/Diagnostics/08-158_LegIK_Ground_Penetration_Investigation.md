# 08-160 — Fuentes de movimiento: importado, código y manual

## Objetivo

Implementar tres fuentes concretas de movimiento que produzcan `SemanticPose` de forma determinista y reutilicen la infraestructura de movilidad implementada en 08-159.

Las fuentes requeridas son:

1. **Imported Motion Source:** recibe un `MotionClip` retargeteado y genera `SemanticPose`.
2. **Procedural Motion Source:** genera movimiento mediante código, por ejemplo, una oscilación configurable del codo.
3. **Manual Motion Source:** permite establecer y modificar roles semánticos mediante una API.

Las tres deben producir `SemanticPose` reproducible y ser compatibles con el contrato común `ISemanticMotionSource`.

La fuente procedural debe poder registrarse y reproducirse mediante `MobilityController`.

## Dependencias obligatorias

- 08-159 — Capa de movilidad: fuentes y mezcla.
- 08-152 — Retargeting de fuentes con rotaciones.
- 08-153 — Retargeting de fuentes con posiciones 3D.

Reutilizar las implementaciones existentes. No volver a implementar sus responsabilidades.

## Estado arquitectónico conocido

08-159 implementó:

- `Engine/Animation/ISemanticMotionSource.hpp`
- `Engine/Animation/MobilityController.hpp`
- `Engine/Animation/ConstantSemanticMotionSource.hpp`
- `Engine/Animation/ClipSemanticMotionSource.hpp`

También existen:

- `Engine/Animation/SemanticPose.hpp`
- `Engine/Animation/SemanticPoseRetargeter.hpp`
- `Engine/Animation/PositionBasedRetargeter.hpp`
- `Engine/MotionIO/BvhSemanticPoseRetarget.hpp`

La infraestructura de movilidad ya administra fuentes mediante interfaz, pesos, capas y activación.

La fuente `ClipSemanticMotionSource` creada para 08-159 fue una fuente mínima de validación. No asumir que ya implementa todo el flujo de retargeting requerido por esta tarea.

## Restricciones obligatorias

- No modificar el contrato de `ISemanticMotionSource` salvo incompatibilidad demostrable.
- No reimplementar `MobilityController`.
- No duplicar los retargeters de 08-152 y 08-153.
- No modificar las fórmulas existentes de retargeting.
- No modificar el comportamiento de mezcla de 08-159.
- No introducir dependencias externas.
- No introducir ECS ni un sistema general de animación prematuro.
- No acoplar las fuentes a OpenGL, Scene, ModelRenderer ni a un modelo concreto.
- No utilizar índices de huesos como identificadores de roles.
- No inventar rotaciones o posiciones cuando una fuente carezca de esas capacidades.
- No modificar el roadmap.
- No realizar commits.

## Fase 1 — Auditoría de integración

Antes de implementar, inspeccionar:

### Infraestructura de movilidad

- `Engine/Animation/ISemanticMotionSource.hpp`
- `Engine/Animation/MobilityController.hpp`
- `Engine/Animation/ConstantSemanticMotionSource.hpp`
- `Engine/Animation/ClipSemanticMotionSource.hpp`

Determinar:

- Contrato exacto de evaluación.
- Cómo se registran las fuentes.
- Cómo se asignan pesos y capas.
- Cómo se evalúa el controlador para un tiempo absoluto.
- Cómo se combinan poses y qué sucede con roles ausentes.
- Qué operaciones están disponibles para registrar, activar y retirar fuentes.

No modificar estos contratos sin necesidad demostrada.

### Retargeting

Inspeccionar las implementaciones reales de 08-152 y 08-153.

Determinar:

- Cómo se convierten las rotaciones observadas a deltas semánticos.
- Cómo se convierten las posiciones 3D a orientaciones semánticas.
- Qué referencias de origen y destino son necesarias.
- Qué capacidades requiere cada retargeter.
- Cómo se manejan roles ausentes, proxies y datos derivados.
- Qué datos deben prepararse antes de evaluar una fuente.

No asumir que cualquier `MotionClip` puede retargetearse sin configuración adicional.

### MotionClip

Inspeccionar el modelo de datos actual:

- Timestamps.
- Rotaciones locales.
- Posiciones.
- Root motion.
- Capacidades.
- Roles semánticos disponibles.
- Metadatos de origen.

Comprobar cómo se evalúa una muestra por tiempo absoluto y cómo se comporta fuera del intervalo temporal.

### Informe de auditoría

Documentar las APIs reutilizables, limitaciones y arquitectura propuesta.

Continuar con la implementación si no existe un bloqueo. Si se requiere cambiar una abstracción completada, detenerse y justificarlo antes de modificarla.

## Fase 2 — Fuente importada retargeteada

Implementar una fuente que reciba un `MotionClip` y produzca `SemanticPose` mediante los retargeters existentes.

Requisitos:

- Implementar `ISemanticMotionSource`.
- Recibir explícitamente los datos de configuración necesarios para el retargeting.
- Reutilizar 08-152 para las rotaciones.
- Reutilizar 08-153 para las posiciones 3D.
- Evaluar usando tiempo absoluto.
- Respetar timestamps irregulares.
- Respetar las capacidades disponibles.
- No convertir roles `Proxy` o `Derived` en datos observados.
- No inventar datos ausentes.
- Informar errores de configuración, capacidades incompatibles o muestras no evaluables.
- No modificar el `MotionClip` original.
- Mantener resultados deterministas.

La fuente debe soportar los caminos de rotación y posición que sean válidos según las capacidades del clip.

Si una fuente contiene ambos tipos de información, documentar cómo se combinan o cómo se selecciona el camino de evaluación, sin introducir una composición ambigua.

No crear importadores nuevos ni duplicar la evaluación de `MotionClip`.

## Fase 3 — Fuente procedural

Implementar una fuente procedural que implemente `ISemanticMotionSource`.

Caso obligatorio: oscilación del codo.

Parámetros configurables:

- `SemanticRoleKey` del codo.
- Amplitud angular.
- Frecuencia.
- Fase inicial.
- Eje local de rotación.
- Activación/desactivación.

Comportamiento:

- Evaluar usando tiempo absoluto.
- Generar una rotación delta local válida.
- Producir una `SemanticPose`.
- Mantener los parámetros independientes del estado de reproducción.
- Permitir evaluar cualquier instante sin reproducir previamente los instantes anteriores.
- Validar parámetros finitos y rangos válidos.
- No modificar huesos ni transforms del modelo.

Ejemplo conceptual:

`angle(t) = amplitude * sin(2π * frequency * t + phase)`

Utilizar las convenciones de composición de `SemanticPose`. No sumar componentes de quaternion directamente.

La fuente debe ser determinista: mismos parámetros y tiempo producen la misma pose.

No introducir acumulación basada en DeltaTime.

## Fase 4 — Integración procedural con MobilityController

Registrar la fuente procedural mediante `ISemanticMotionSource` en `MobilityController`.

Demostrar que:

1. El controlador puede evaluarla mediante tiempo absoluto.
2. La oscilación del codo aparece en la `SemanticPose` final.
3. Otros roles no cambian accidentalmente.
4. Cambiar la amplitud o frecuencia modifica el movimiento esperado.
5. Desactivar la fuente elimina su contribución.
6. Evaluar nuevamente el mismo instante produce el mismo resultado.

Comprobar también que puede coexistir con otra fuente registrada en una capa compatible, respetando las reglas de mezcla de 08-159.

No añadir condiciones especiales a `MobilityController` para reconocer fuentes procedurales.

## Fase 5 — Fuente manual por roles

Implementar una fuente manual que permita definir una `SemanticPose` mediante una API semántica.

Debe implementar `ISemanticMotionSource`.

API mínima:

- Establecer la rotación delta de un rol.
- Consultar la rotación delta actual.
- Restablecer un rol.
- Comprobar si un rol está disponible.
- Evaluar la pose manual mediante tiempo absoluto.
- Informar errores para roles inexistentes o valores inválidos.

Caso obligatorio:

Modificar el codo mediante API y comprobar que la `SemanticPose` resultante contiene la modificación esperada.

Requisitos:

- Utilizar `SemanticRoleKey`.
- No utilizar índices de huesos.
- No modificar directamente el esqueleto.
- No alterar la referencia original.
- Validar quaternions.
- Mantener la evaluación determinista.
- Definir claramente el comportamiento de roles no establecidos.

Las modificaciones manuales deben ser explícitas y no depender de llamadas anteriores a `Evaluate`.

## Fase 6 — Pruebas deterministas

Crear pruebas independientes para las tres fuentes.

### Fuente importada

- Evaluar un clip con rotaciones.
- Verificar la reutilización del retargeting 08-152.
- Evaluar un clip con posiciones 3D.
- Verificar la reutilización del retargeting 08-153.
- Evaluar dos veces el mismo tiempo.
- Evaluar tiempos diferentes.
- Comprobar timestamps irregulares.
- Comprobar roles no mapeados.
- Comprobar capacidades ausentes.
- Comprobar que el clip original no cambia.

### Fuente procedural

- Evaluar el mismo tiempo varias veces.
- Comprobar amplitud.
- Comprobar frecuencia.
- Comprobar fase.
- Comprobar eje local.
- Comprobar desactivación.
- Comprobar parámetros inválidos.
- Comprobar que otros roles permanecen intactos.

### Integración con MobilityController

- Registrar la fuente procedural.
- Evaluar el controlador.
- Comprobar el cambio del codo.
- Comprobar que el resultado es reproducible.
- Desactivar la fuente y comprobar que desaparece su contribución.
- Combinarla con otra fuente sin modificar `MobilityController`.

### Fuente manual

- Modificar el codo mediante API.
- Evaluar y consultar la pose.
- Repetir la evaluación y comparar resultados.
- Restablecer el codo.
- Probar un rol inexistente.
- Probar valores inválidos.
- Comprobar que la referencia original permanece intacta.

### Aislamiento

- Las fuentes no comparten estado mutable accidentalmente.
- Modificar una fuente no altera otra.
- La evaluación no modifica los datos originales.
- No existen dependencias de orden de evaluación.
- Los resultados no dependen de DeltaTime acumulado.

## Fase 7 — Build y regresiones

Ejecutar:

- Build Debug.
- Build Release.
- Suites de pruebas nuevas.
- CTest Debug.
- CTest Release.
- Pruebas de Animation.
- Pruebas de Mobility Layer.
- Pruebas de MotionIO.
- Pruebas de retargeting.
- Pruebas de Rig Serialization.

Registrar resultados exactos.

No ocultar fallos intermitentes o preexistentes.

No ejecutar la App si los criterios pueden validarse mediante pruebas automatizadas.

## Archivos candidatos

Consultar primero las ubicaciones reales.

Posibles ubicaciones:

- `Engine/Animation/` para las fuentes concretas.
- `Engine/Animation/ISemanticMotionSource.hpp`.
- `Engine/Animation/MobilityController.hpp`.
- `Engine/Animation/SemanticPose.hpp`.
- `Engine/Animation/SemanticPoseRetargeter.hpp`.
- `Engine/Animation/PositionBasedRetargeter.hpp`.
- `Engine/MotionIO/BvhSemanticPoseRetarget.hpp`.
- `Tests/Pure/Animation/`.
- `Tests/Pure/MotionIO/`.

No duplicar clases existentes ni modificar interfaces completadas sin justificación.

## Informe final

Crear:

`Docs/Diagnostics/08-160_MotionSources_Report.md`

Incluir:

- Auditoría de integración.
- Arquitectura final.
- Fuente importada y retargeters reutilizados.
- Fuente procedural y parámetros.
- Integración procedural con `MobilityController`.
- API de fuente manual.
- Ejemplo de modificación manual del codo.
- Garantías de determinismo.
- Capacidades soportadas y limitaciones.
- Resultados de pruebas Debug y Release.
- Archivos creados y modificados.
- Criterios completados y pendientes.

## Criterios de cierre

La tarea solo se considera completada cuando:

1. La fuente importada produce `SemanticPose` mediante retargeting existente.
2. La fuente procedural produce `SemanticPose` reproducible.
3. La fuente procedural funciona a través de `MobilityController`.
4. La fuente manual permite modificar el codo mediante API.
5. Las tres fuentes respetan `ISemanticMotionSource`.
6. Las pruebas demuestran determinismo, aislamiento y ausencia de regresiones.

No declarar completada una fuente que solo tenga una interfaz sin evaluación funcional.

No modificar el roadmap ni crear tareas auxiliares.

**Sin commits.**