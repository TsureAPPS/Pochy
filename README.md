# Pochy

Mini aplicación ultraligera y multiplataforma (**Linux** y **Windows**) para colocar GIFs animados o imágenes de personajes flotando en tu escritorio.

- **Sitio web y documentación:** https://tsureapps.github.io/Pochy/
- **Releases y binarios:** https://github.com/TsureAPPS/Pochy/releases/latest
- **Catálogo TsureAPPS:** https://tsureapps.github.io/.github/

## Instalación rápida

### Linux (x86_64)

```bash
curl -fsSL https://tsureapps.github.io/Pochy/install.sh | bash
```

Instala `pochy` en `~/.local/bin/pochy` (sin `sudo`) y crea el lanzador de escritorio e icono para abrirlo desde tu menú de aplicaciones.

### Windows (x86_64 · PowerShell)

```powershell
irm https://tsureapps.github.io/Pochy/install.ps1 | iex
```

Instala `pochy.exe` en `%LOCALAPPDATA%\Pochy` (sin permisos de administrador), agrega la ruta al `PATH` de usuario y crea el acceso directo en el Menú Inicio.

### Descarga manual

Descarga el binario ejecutable directamente desde la [última release](https://github.com/TsureAPPS/Pochy/releases/latest):

- **Linux (x86_64):** `pochy-linux-x86_64`
- **Windows (x86_64):** `pochy-windows-x86_64.exe`

También puedes pasar una imagen o GIF directamente por línea de comandos (o arrastrando un archivo sobre el personaje en Windows):

```bash
pochy /ruta/al/personaje.gif
```

## Características principales

- **Ventana sin bordes y fondo transparente real** (per-pixel alpha)
- **Siempre encima** de otras ventanas
- **Eliminación inteligente de cualquier color de fondo:** al elegir un GIF o imagen se abre automáticamente un **selector de color de fondo** (preseleccionado con el color detectado en los bordes: blanco, negro, verde croma, pastel, etc.) con suavizado de contorno y descontaminación de halo. Si pulsas **Cancelar**, mantiene la imagen original intacta.
- **Recorte automático** del margen transparente sobrante
- **Click-through** en las zonas transparentes alrededor del personaje
- **Ícono de importación por defecto** cuando aún no hay imagen seleccionada (para nunca perder la ventana)
- **Múltiples personajes simultáneos:** cada personaje guarda su propio perfil independiente (GIF, posición, tamaño y color de fondo). Pulsa **`O`** sobre cualquier personaje para abrir el gestor y **añadir nuevos**, **abrir varios a la vez**, **cerrarlos** o **eliminarlos**.
- **Modo ajuste opaco y fluido (`Ctrl`):** pausa el GIF, desactiva la transparencia temporalmente y muestra un borde con 4 esquinas agarrables para redimensionar sin lag incluso en GIFs largos.

## Controles

| Acción | Control |
| :--- | :--- |
| Mover personaje | **Click izquierdo + arrastrar** |
| Modo ajuste de tamaño (pausa GIF + fondo opaco + borde y esquinas) | Tocar **`Ctrl`** con el mouse encima (arrastra cualquier borde/esquina; vuelve a tocar **`Ctrl`** para reanudar) |
| Gestor de múltiples personajes (añadir, abrir varios, cerrar, eliminar) | Tecla **`O`** (con mouse encima) |
| Cambiar tamaño rápido | **Rueda del ratón** (arriba / abajo) |
| Elegir / cambiar GIF o imagen | **Click derecho** (abre explorador + selector de color de fondo) |
| Reabrir selector de color de fondo | Tecla **`C`** (con mouse encima) |
| Restablecer tamaño (200 px) | Tecla **`R`** |
| Cambiar modo de quitar fondo | Tecla **`W`** (*Inteligente bordes → Global → Desactivado*) |
| Ajustar tolerancia del color de fondo | Teclas **`+`** / **`-`** |
| Cerrar Pochy | **Mouse encima + tecla `X`**, **Click medio**, **`Esc`**, **`Q`** o **`Alt+F4`** |

## Formatos soportados

`GIF` (animados con timings originales), `PNG`, `JPG/JPEG`, `BMP`, `TGA`, `PSD`.

## Compilar desde código fuente

```bash
# Solo Linux (requiere gcc)
make linux

# Solo Windows desde Linux (requiere zig en PATH o ZIG=/ruta/a/zig)
make windows

# Ambos binarios
make all
```

### Ubicación de perfiles y configuración guardada

- **Linux:** `~/.config/pochy/pets/pet_<id>.conf`
- **Windows:** `%APPDATA%\Pochy\pets\pet_<id>.conf`

## Licencia

[MIT](./LICENSE)
