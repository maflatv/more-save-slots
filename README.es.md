# More Save Slots

Mod para **The Binding of Isaac: Repentance+** que da a cada una de las 3 ranuras **tres archivos de partida**: 9 archivos con una sola cuenta de Steam. **No necesita REPENTOGON.**

- En el menú de partidas, pulsa **Q / E** para cambiar el archivo de la ranura seleccionada (**LB / RB** con mando).
- El primer archivo de cada ranura (**ORIGINAL**) es el de siempre, en Steam Cloud si lo usas.
- **COPY 2** y **COPY 3** se guardan solo en este PC, nunca en Steam Cloud.

Funciona con las versiones de Steam **v1.9.7.20** y **v1.9.7.21** en Windows.

## Instalación

1. Descarga **`MoreSaveSlotsInstaller.exe`** de la [última versión](https://github.com/maflatv/more-save-slots/releases/latest).
2. Cierra el juego, abre el instalador, deja marcada la carpeta del juego y pulsa **Install / Update**. Antes hace una copia de seguridad de tus partidas.
3. Abre el juego desde Steam como siempre.

Para quitarlo, abre el instalador otra vez y pulsa **Uninstall**. Desinstalar nunca borra partidas.

**Instalación manual:** copia `dinput8.dll` del zip junto a `isaac-ng.exe`. Para desinstalar, borra ese archivo. Si ya hay un `dinput8.dll`, es de otro mod: no se pueden tener los dos.

## Cómo se usa

En el menú de partidas, cada tarjeta tiene tres pestañas: **ORIGINAL**, **COPY 2** y **COPY 3**. Selecciona una tarjeta y pulsa **Q / E** (o **LB / RB**) para cambiar su archivo. La tarjeta muestra el progreso de ese archivo, y todo lo que hagas con él (jugar, continuar, borrar) solo le afecta a él. La elección se recuerda en cada ranura.

Una copia nueva es una partida vacía: no se copia nada de la original.

## A tener en cuenta

- Cada archivo tiene sus propios desbloqueos, su progreso y su partida en curso.
- **Los datos que guardan los mods se comparten** entre los tres archivos de una ranura.
- Steam Cloud no guarda COPY 2 ni COPY 3. Haz tus propias copias de seguridad.
- Al desinstalar, COPY 2 y COPY 3 siguen en tu PC. Si lo instalas otra vez, vuelven.
- **Después de una actualización del juego**, puede que el mod no reconozca la versión nueva. Entonces muestra un aviso, no cambia nada y el juego usa tus archivos originales hasta que se actualice el mod.
- El mando funciona con XInput (mandos de Xbox, u otros mediante Steam Input). Todavía no se ha probado con un mando físico: [cuéntame](https://github.com/maflatv/more-save-slots/issues) lo que veas.
- No se ha probado el juego online con el mod instalado.

## Configuración

`more_save_slots.ini`, junto a `isaac-ng.exe`:

```ini
[MoreSaveSlots]
Slot1=0      ; archivo de la ranura 1: 0 = ORIGINAL, 1 = COPY 2, 2 = COPY 3
Slot2=0
Slot3=0
KeyPrev=81   ; códigos de tecla virtual de Windows, en decimal (81 = Q, 69 = E)
KeyNext=69
```

Si algo falla, `more_save_slots.log`, en la misma carpeta, dice qué hizo el mod.

## Si vienes de la 1.x (REPENTOGON)

La 2.0.0 es un mod distinto: funciona **sin** REPENTOGON y no actúa dentro de él. Si juegas con REPENTOGON, quédate en la [1.0.1](https://github.com/maflatv/more-save-slots/releases/tag/v1.0.1). Si pasas a la 2.0.0 y tienes en el PC archivos 4-9 de la 1.x, el instalador muestra **Import my 1.x files…**: marca los que quieras seguir usando y pasan a COPY 2 / COPY 3 (archivo 4 → ranura 1, COPY 2; 5 → ranura 2; 6 → ranura 3; 7-9 → COPY 3). Importar es opcional: un hueco vacío empieza un archivo nuevo, como siempre. Se copian logros, estadísticas y bestiario, no una partida a medias. No se sustituye nada que no marques y confirmes, antes se hace una copia de seguridad y tus archivos 1.x no se modifican. La descarga no incluye ninguna partida guardada.

## Cómo funciona

El juego carga `dinput8.dll` en lugar del de Windows, y este le reenvía las llamadas. El juego sigue viendo las ranuras 1-3; el mod solo cambia el número en el nombre de los archivos en disco:

| Ranura | ORIGINAL | COPY 2 | COPY 3 |
|---|---|---|---|
| 1 | 1 | 4 | 7 |
| 2 | 2 | 5 | 8 |
| 3 | 3 | 6 | 9 |

Lo hace con `persistentgamedataN`, `gamestateN` y `rerunstateN`, en `Documents\My Games\Binding of Isaac Repentance+`. Mientras hay una copia cargada, apaga el indicador de Steam Cloud del juego; `options.ini` conserva siempre tu ajuste real. No envía ni descarga nada por internet.

## Compilar

Requisitos: Build Tools de Visual Studio (MSVC x86 y Windows SDK) y, para el instalador, ".NET desktop build tools".

```
vanilla\build.bat              compila vanilla\bin\dinput8.dll
vanilla\installer\build.bat    compila vanilla\installer\dist\MoreSaveSlotsInstaller.exe con la DLL dentro
```

El resto del repositorio (`src/`, `installer/`, `workshop/`) es el plugin 1.x para REPENTOGON.

## Créditos y licencia

Hecho por MaflaTV. The Binding of Isaac es de Edmund McMillen y Nicalis; este mod no incluye ningún archivo del juego. GPL-2.0, ver [LICENSE](LICENSE).
