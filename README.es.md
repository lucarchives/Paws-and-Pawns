<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/paws-and-pawns-fond-sombre.png">
    <img src="logo/paws-and-pawns-fond-clair.png" alt="Paws and Pawns" width="480">
  </picture>
</p>

<p align="center">
  Ajedrez con gatos, para Nintendo Switch, en formato homebrew.<br>
  <a href="README.md">English</a> | <a href="README.fr.md">Français</a> | <b>Español</b> | <a href="README.ru.md">Русский</a>
</p>

![Inicio, perfil y ajustes](apercu/01-accueil.png)

Cada pieza es un gato, cada bot es un gato, y el que sonríe cuando te equivocas es el **Chesshire** (chess + gato de
Cheshire). Detrás de los bigotes hay una aplicación de ajedrez completa: bots, lecciones, aperturas, problemas y análisis
de partidas, todo sin conexión. Chess.com y Lichess necesitan Wi-Fi.

> [!IMPORTANT]
> **Paws and Pawns está en desarrollo y todavía no hay ninguna versión publicada.** Las capturas muestran la
> interfaz en inglés. Ya puedes [compilar la aplicación](#compilación) por tu cuenta. Las últimas novedades (sesión del
> día, habilidades, logros, finales, ratones y aviso antes de un error grave) aún no están en el código fuente: llegarán
> con la próxima actualización.

## Los gatos

![Las doce piezas](apercu/02-pieces.png)

Cada gato conserva la señal de su pieza: cruz, corona, almenas, mitra, cuerpo sentado y cola, o cabeza pequeña.

| En el tablero | Significado |
| --- | --- |
| Huella | La pieza puede ir ahí |
| Arañazos | La pieza puede capturar ahí |
| Rey erizado | Jaque |
| Casillas amarillo pálido | Última jugada |
| Flecha roja | Amenaza |

![El tablero y sus señales](apercu/03-plateau.png)
![Retratos de los bots y de los grandes jugadores](apercu/04-portraits.png)

## Funciones

### Jugar

- **18 bots** de 250 a 3000 Elo, cada uno con su carácter, su repertorio de aperturas y su estilo. Los tres Maestros
  juegan con Stockfish 11.
- **16 grandes jugadores**, de Morphy a Carlsen: bots que imitan sus aperturas y su estilo, con la fuerza que elijas.
- **Dos jugadores en una consola**, con la pantalla táctil o con un Joy-Con cada uno.
- **Relojes, blitz y Chess960**, contra los bots o entre dos.
- **En línea en Lichess**: rápidas, clásicas, por correspondencia y desafíos.
- **Reanudar, abandonar o deshacer una jugada** cuando haga falta.

![Elegir rival y tipo de partida](apercu/05-jouer.png)

### Aprender

- **36 lecciones de aperturas**, con sus variantes dentro de cada apertura. Durante una lección también puedes jugar las
  otras respuestas del rival y ver adónde llevan.
- **30 lecciones interactivas**, de las bases a los finales, y 16 partidas célebres comentadas. Las seis primeras
  enseñan a mover cada pieza, atrapando ratones.
- **8 finales contra Stockfish**: para ganarlos, o para aguantar hasta las tablas.
- **Problemas**: 100 niveles y 4676 posiciones sin conexión, además de los problemas de Lichess por tema.
  Si te equivocas, el gato juega la respuesta que castiga tu jugada, y el problema vuelve al día siguiente.
- **Orden por dificultad**, indicada por tres gatos que crecen.
- **Entrenamiento en directo**: jugadas posibles, amenazas, mejores jugadas y jugadas anticipadas; cada ayuda se puede
  desactivar.

![Aperturas y variantes](apercu/06-ouvertures.png)
![Lecciones, ratones que atrapar, finales y problemas](apercu/07-apprendre.png)

### Progresar

- **Sesión del día**: unos minutos con tus errores, una apertura, problemas y una lección o un final.
- **12 habilidades**, como la horquilla, la clavada o el enroque, que suben de nivel cuando las usas en tus partidas y
  problemas. La aplicación también muestra los temas que más fallas.
- **12 logros** con ocho grados, de Gatito a León. Los últimos conseguidos aparecen en tu perfil.
- **Aviso antes de un error grave** en el entrenamiento: cuando una jugada pierde mucho, el gato te deja deshacerla. Se
  puede desactivar.
- **Análisis completo** calculado en la consola: jugadas brillantes, errores, ocasiones perdidas, errores graves,
  precisión y mejor jugada.
- **Mis errores**: los fallos de tus partidas se convierten en problemas, que vuelven hasta que los comprendas.
- **Perfil e historial**: Elo estimado, mejores aperturas, resultados contra cada bot y exportación PGN.
- **Perfiles de Chess.com**: puntuaciones y archivos de cada mes, con el análisis de la partida que elijas.

![Sesión del día, errores, aviso, entrenamiento e historial](apercu/08-progresser.png)
![Habilidades, temas por mejorar y logros](apercu/12-competences.png)
![Terminar y analizar una partida](apercu/09-bilan.png)

### Escuchar

- **Una voz para cada bot**, hecha con grabaciones de gatos de verdad. Tu rival te saluda, se ríe por lo bajo cuando gana
  una pieza y suena sorprendido o decepcionado cuando las cosas le van mal. Los jugadores famosos toman prestadas estas voces.
- **Un vals en los menús**, y sin música durante una partida o un ejercicio.
- **Dos volúmenes separados** para los efectos de sonido y la música.

![Ajustes con los dos volúmenes, y créditos](apercu/11-reglages.png)

### En tu idioma, con tus colores

La aplicación está disponible en **13 idiomas** y sigue el de la consola. Ofrece nueve temas de color, entre ellos Claro y
OLED. Además de los gatos, puedes elegir ratones, gatos contra ratones o piezas clásicas.

![Temas OLED y Claro](apercu/10-themes.png)

## Instalación

Hace falta una Switch que ya ejecute homebrew.

1. Cuando salga la primera versión, descarga el `.zip` desde la [página de versiones](https://github.com/lucarchives/Paws-and-Pawns/releases). Hasta entonces, puedes [compilar la aplicación](#compilación).
2. Extráelo en la raíz de la tarjeta SD. La aplicación queda en `switch/pawsandpawns.nro`.
3. Abre **Paws and Pawns** desde el Homebrew Menu.

Los ajustes, las partidas y el progreso se guardan en `switch/PawsAndPawns/`.

## Controles

La pantalla táctil funciona en todas partes: toca o arrastra las piezas, y toca las indicaciones de los botones.

| Acción | Mando | Joy-Con de lado |
| --- | --- | --- |
| Mover el cursor | Cruceta o palanca | Palanca |
| Confirmar | A | Botón derecho |
| Volver, cancelar | B | Botón inferior |
| Deshacer, pista o análisis | X | Botón superior |
| Girar el tablero, ver la solución | Y | Botón izquierdo |
| Jugada anterior / siguiente | L / R | SL / SR |
| Primera / última jugada | ZL / ZR | |
| Salir de la partida | + | + o − |
| Abandonar (entrenamiento: ayudas) | − | En el menú Salir |

Para jugar entre dos, abre **Dos jugadores** y elige:

- **Táctil**: se comparte la pantalla. También se puede compartir un solo mando.
- **2 Joy-Con**: separa los Joy-Con y toma uno cada uno. Solo mueve las piezas quien tiene el turno. También
  sirven dos mandos completos, y la pantalla táctil sigue activa. Si un mando se desconecta, la partida continúa
  con la pantalla táctil.

## Cuentas en línea

- **Chess.com** es de solo lectura: su
  [API pública](https://support.chess.com/en/articles/9650547-what-is-the-pubapi-and-how-do-i-use-it) no permite
  que otras aplicaciones hagan jugadas. Paws and Pawns solo pide el nombre de usuario, nunca la contraseña.
- **Lichess**: las partidas usan la Board API oficial y un token personal con el permiso `board:play`. El token se
  guarda sin cifrar en la tarjeta SD: cierra la sesión antes de prestarla.
- Los problemas y ejercicios de Lichess no necesitan cuenta.

## Compilación

Solo hace falta Docker.

```sh
./build.sh
```

El script compila la aplicación, ejecuta las pruebas y crea `dist/pawsandpawns.nro` y el paquete para la tarjeta SD,
`dist/PawsAndPawns-1.0.0.zip`.

| Carpeta | Contenido |
| --- | --- |
| `src/` | Código de la aplicación (C++17, SDL2) |
| `assets/` | Fuentes, imágenes, sonidos, traducciones, problemas y aperturas |
| `tests/` | Pruebas de reglas, datos, lecciones e interfaz |
| `tools/` | Scripts que generan los dibujos, los sonidos y los datos |
| `third_party/` | Stockfish 11 |
| `logo/`, `apercu/` | Logotipo y capturas |

El Elo de los bots es orientativo: se ajustó con partidas entre bots y contra un Stockfish limitado.

## Traducciones

El francés es el idioma de partida; las demás traducciones se escribieron con ayuda de una IA, y se agradecen las
correcciones de hablantes nativos. Cada idioma es un archivo, `assets/lang/<código>.tsv`: la frase francesa, una
tabulación y su traducción. `python3 tools/textes.py verifie` indica lo que falta.

## Créditos y licencia

Creado por **lucarchives**. Paws and Pawns se basa
en [Chess NX v2](https://github.com/DanyBOMB/Chess-NX) de DanyBOMB (MIT). También utiliza
[Stockfish](https://github.com/official-stockfish/Stockfish) y los problemas y aperturas de
[Lichess](https://database.lichess.org/). Las voces de los gatos son grabaciones de
[Wikimedia Commons](https://commons.wikimedia.org/), de Tobias Puderer, PantheraLeo1359531, Dan Crosby, Luisalvaz y
otros autores. Las imágenes, los sonidos, las fuentes y los datos tienen sus propias licencias, indicadas en
[THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES).

Paws and Pawns es software libre bajo la [GPLv3](COPYING). Si compartes el `.nro`, comparte también su código fuente.

Proyecto no oficial, sin relación con Nintendo, Chess.com ni Lichess.
