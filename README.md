# SplatHome-NX

Menú HOME personalizado (reemplazo de qlaunch) para Nintendo Switch con Atmosphère, inspirado en un
concepto de interfaz "estilo Splatoon": fondo degradado con los colores de tus Joy-Con, barra lateral de
cristal esmerilado, tarjeta grande de **Playing**, fila de juegos grande, panel del juego seleccionado y
carpetas.

Está construido sobre **HomeNX / SwitchU** (xmake + devkitA64 + renderizador nxui con deko3d) y añade una
pantalla nueva, `splathome`, que se elige con `config/SwitchU/frontend.txt`.

> ⚠️ **Proyecto experimental. No se ha probado en hardware real.** Úsalo bajo tu responsabilidad y ten
> siempre una forma de volver atrás (ver "Desinstalar / volver").

![Simulación del diseño](screenshots/splathome-preview.png)

*La imagen de arriba es una **simulación** generada con PIL (`tools/splathome_preview.py`), **no una captura
de la consola**: usa las mismas coordenadas, colores y fuentes (Inter) que `SplatHomeView.cpp` y los iconos
reales de la eShop de cada juego (propiedad de sus dueños, solo como ilustración), con Joy-Con morado neón /
naranja neón. Con los colores de reserva (sin mandos) se ve así:
[splathome-preview-fallback.png](screenshots/splathome-preview-fallback.png).*

## Novedades build 4 (probado por el usuario: build 3 en Switch OLED, emuMMC)

- **Atajos en modo aplicación** (Bacan Shop, Sphaira, Greeny): se abren con toda la memoria, como al
  mantener R sobre un juego. hbloader (de `atmosphere/hbl.nsp`) ocupa el lugar de un **juego instalado**
  (el primero que se pueda, o el de `host=` en `config/SwitchU/splathome_apps.ini`); el juego no se toca.
  `*_mode=applet` vuelve al modo applet. Al salir del homebrew se vuelve al HOME.
- **Pantalla negra al abrir un atajo por segunda vez**: los atajos ya no usan el Álbum/applet por defecto
  y cada lanzamiento bloquea nuevas pulsaciones hasta que el HOME se cierra (antes un doble Ⓐ o Ⓐ + toque
  podía encolar un segundo lanzamiento del Álbum detrás del primero).
- **Noticias**: ya no abren Prelude; se leen las noticias guardadas en la consola (las de Nextendo cuando
  Prelude está en modo Nextendo) y se muestran en el panel y en un lector de cristal.
- Pestaña **Inf** (antes DLC): desarrollador, ID, versión, ubicación, tamaño, tiempo de juego, última vez.
- Cristal líquido (desenfoque real del fondo + brillo especular), sombra suave de la tarjeta Playing,
  carpetas como el concepto, carpeta abierta sin "puntas", iconos minimalistas de Switch y cartucho.
- Registros para diagnóstico: `sdmc:/config/SwitchU/*.log`.
- Revisión de estabilidad: si un lanzamiento no responde en 8 s el HOME se desbloquea solo (antes podía
  quedar congelado en "Iniciando..."), un juego normal ya no se confunde con el homebrew de un atajo,
  `host=` solo se usa si ese juego está instalado, el `.ini` no se reescribe si la SD falla, la lista de
  noticias se desplaza con la selección y el cristal no se apaga por un solo tirón (p. ej. al despertar).

## Descarga

Release [`ultima`](https://github.com/weedkush43/Tema-nuevo/releases/tag/ultima) → **`SplatHome-NX.zip`** (lo genera GitHub Actions en cada
push a `main`).

## Instalación

1. Necesitas una Switch con **Atmosphère**.
2. Descomprime `SplatHome-NX.zip` en la **raíz de la microSD**. Añade/actualiza:
   - `atmosphere/` (el menú HOME de HomeNX y su daemon),
   - `switch/SwitchU/` (recursos, Sphaira, Loader, NXToggle, CardsNX…),
   - `config/SwitchU/frontend.txt` con el texto `splathome` (hace que SplatHome sea la pantalla HOME).
3. Reinicia la consola.

Para cambiar de tema: botón **+** → *Cambiar tema HOME…* (HomeNX, CardsNX, XCIFlow, PS Vita) o edita
`sdmc:/config/SwitchU/frontend.txt` (`splathome`, `homenx`, `cards`, `xciflow`, `psvita`).

## Qué hay en la pantalla

| Zona | Qué hace |
|---|---|
| Fondo | Degradado diagonal suave con los colores del cuerpo de los Joy-Con conectados (modo portátil y luego mando 1; `hidGetNpadControllerColorSplit`, si no `…Single`). Se consulta cada ~1 s y se aclara un 45 % hacia blanco (tono pastel). Sin mandos: azul `#2D45E8` y lima `#C8F000`. |
| Barra lateral | 7 iconos redondos: **Usuario** (punto verde = conectado a internet; abre el selector de perfil), **Noticias** (aviso: aún no disponible), **eShop**, **Álbum**, **Mandos** (sincronizar), **Ajustes** (ajustes de la consola de HomeNX) y **Apagado** (suspender / reiniciar / apagar). |
| Arriba a la derecha | Reloj, Wi-Fi y batería (con %). |
| Fila superior | Icono de cuadrícula + "Recent". Tarjeta alta **Playing** con el juego abierto (o el más reciente, con la etiqueta "Recent") y a continuación los juegos instalados como iconos grandes redondeados, del más reciente al más antiguo (por `lastPlayed`), seguidos de los cartuchos XCI. Foco = borde blanco + ligero zoom, desplazamiento suave. |
| Panel del juego (abajo izq.) | Título en grande, pestañas **Achievements / News / DLC** y ayudas Ⓐ Open, Ⓧ Close, + Options. A la derecha, 4 miniaturas hechas con el arte del juego. En *Achievements* muestran datos reales (tiempo jugado, veces abierto, versión, editor); en *DLC*, el número de DLC instalados (vía `nsListApplicationContentMetaStatus`); el resto son textos de relleno. |
| Carpetas (abajo der.) | Carpetas de 2×2 con mini-cuadrícula de iconos y tira de desplazamiento (flechas + cuadrícula). Ⓐ abre la carpeta como lista para lanzar un juego. |

### Controles

- **Cruceta / stick**: moverse entre barra lateral, fila de juegos, panel del juego y carpetas.
- **Ⓐ**: abrir el juego / la acción / la carpeta. **Ⓑ**: volver a la fila (o expulsar un XCI montado).
- **Ⓧ**: cerrar el programa abierto (con confirmación). **Ⓨ**: volver a escanear juegos.
- **L / R**: saltar 4 juegos. **+ / −**: menú de opciones (perfil, música, re-escanear, ajustes, mandos,
  cambiar tema, energía).
- Pantalla táctil: tocar iconos de la barra, juegos y carpetas.

## Limitaciones conocidas

- **Sin probar en hardware real.** El código compila en CI, pero el diseño y la navegación no se han visto
  en una consola.
- **Carpetas automáticas**: no se pueden crear ni editar carpetas propias todavía. Se generan solas:
  *Todos los juegos*, *Cartuchos XCI*, *Homebrew* y una carpeta por editor (si hay ≥ 2 juegos del mismo);
  si no hay información de editor, grupos alfabéticos.
- **Noticias y logros** son marcadores de posición (no hay fuente de noticias ni de logros por juego).
- Las miniaturas del panel reutilizan recortes del icono del juego (no hay capturas/arte extra).
- NXToggle / el gestor todavía no muestran "SplatHome" como opción con nombre (lo verán como HomeNX); el
  menú **+** de SplatHome sí permite cambiar de tema.
- El fondo se dibuja con franjas de degradado (no es un desenfoque real); el "esmerilado" es una capa
  translúcida.
- Si SplatHome se cierra 2 veces seguidas nada más arrancar, el menú vuelve solo al HOME de HomeNX hasta el
  siguiente reinicio (mismo mecanismo de seguridad que CardsNX / XCIFlow / PS Vita).

## Desinstalar / volver

- Volver a HomeNX: escribe `homenx` en `sdmc:/config/SwitchU/frontend.txt` (o usa el menú +).
- Quitar el reemplazo del HOME: sigue las instrucciones de HomeNX (NXToggle → desactivar) descritas en
  [docs/README-HomeNX-original.md](docs/README-HomeNX-original.md).

## Compilar

GitHub Actions (`.github/workflows/build.yml`) usa el contenedor `devkitpro/devkita64` y xmake:
descarga los submódulos fijados (espeak-ng `fbe4b37…`, Atmosphere-libs `d3083af…`, libnxtc `b4b6fb1…`),
empaqueta Sphaira 1.0.8, compila el Loader y lo incrusta, genera el índice GameTDB, compila todo y publica
`SplatHome-NX.zip` en el release `ultima`.

Código nuevo: `projects/splathome/src/` (copia del activity de PS Vita con espacio de nombres `splathome`,
clases `Splat*`, contador de arranques `sdmc:/config/SwitchU/splathome_starting`) y
`SplatHomeView.cpp` (diseño, colores de Joy-Con, navegación). Se registra en `xmake.lua` y en
`projects/menu/src/main.cpp`.

## Créditos

- **HomeNX** por **Adam** (ad3333m) y **SwitchU** por **PoloNX** — base completa de este proyecto
  (menú HOME, daemon, nxui, launcher, ajustes, CardsNX, XCIFlow, tema PS Vita…). GPL-3.0.
- **uLaunch** por XorTroll — inspiración original de SwitchU.
- **Sphaira** por ITotalJustice — incluido sin modificar (GPL-3.0).
- **Atmosphère / Atmosphere-libs** (Atmosphère-NX), **libnx** y **devkitPro**, **espeak-ng**, **libnxtc**
  (PoloNX), SDL2 y el resto de componentes listados en [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- Fuentes: Inter (cards), DejaVu Sans y las incluidas en `romfs/fonts` (ver `romfs/fonts/FONTS.txt`).
- Diseño inspirado en un concepto de fans de una interfaz de Switch con Joy-Con de Splatoon. Nintendo
  Switch, Joy-Con y Splatoon son marcas de Nintendo; este proyecto no está afiliado a Nintendo.

## Licencia

GPL-3.0, igual que HomeNX/SwitchU. Ver [LICENSE](LICENSE) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
