// SPDX-License-Identifier: GPL-3.0-only
#include <string_view>
#include <utility>

namespace Kirby {
// English keys keep page modules readable; Chinese text lives beside each key.
// This table supplies the third language offered by the Qt launcher.
const char *SpanishOverlayText(const char *english) {
    using Pair = std::pair<std::string_view, const char *>;
    static constexpr Pair text[]{
        {"Basic", "General"},
        {"Graphics", "Imagen"},
        {"Controls", "Controles"},
        {"Motion", "Movimiento"},
        {"BASIC SETTINGS", "AJUSTES GENERALES"},
        {"DISPLAY", "IMAGEN"},
        {"BUTTON BINDINGS", "ASIGNACIÓN DE BOTONES"},
        {"MOTION CONTROLS", "INCLINACIÓN Y GIROSCOPIO"},
        {"SETTINGS", "INFORMACIÓN"},
        {"Game Language", "Idioma del juego"},
        {"Launcher (OSD) Language", "Idioma del launcher (OSD)"},
        {"Master volume", "Volumen general"},
        {"Select the game's language: English, French or Spanish, as supported by the USA disc. Applies on the next "
         "game launch.",
         "Elige el idioma del juego: inglés, francés o español, disponibles en el disco de EE. UU. Se aplica al "
         "reiniciar el juego."},
        {"Select the Qt launcher and OSD language. This preference is saved immediately, including when other edits "
         "are discarded. The open launcher reloads it after the game exits.",
         "Elige el idioma del launcher Qt y del OSD. Se guarda inmediatamente, aunque descartes otros cambios. El "
         "launcher abierto lo sincroniza al salir del juego."},
        {"A CJK system font is required for Chinese; English is used when it is unavailable.",
         "El chino necesita una fuente CJK instalada. Si no está disponible, se utiliza el inglés."},
        {"Adjust the complete game mix from 0 to 100%. Set 0% to mute. Drag the slider, or use left/right for 1% "
         "steps. Save and restart the game to apply.",
         "Ajusta todo el audio entre 0 y 100%. El 0% silencia el juego. Arrastra el control o usa izquierda/derecha "
         "para pasos del 1%. Guarda y reinicia para aplicar."},
        {"Could not save the interface language.", "No se pudo guardar el idioma de la interfaz."},
        {"Finish or cancel calibration before saving.", "Termina o cancela la calibración antes de guardar."},
        {"Saved. Changes apply after restarting the game.", "Guardado. Los cambios se aplican al reiniciar el juego."},
        {"Changes apply after restart. Close saves your edits.", "Se aplica al reiniciar. Cerrar guarda los cambios."},
        {"Game settings apply after restarting. Interface language changes immediately. Settings are shared with the "
         "Qt launcher.",
         "Los ajustes del juego se aplican al reiniciar. El idioma de la interfaz cambia inmediatamente. Los ajustes "
         "se comparten con el launcher Qt."},
        {"Game continues behind this menu.", "El juego continúa mientras este menú está abierto."},
        {"Save  [S]", "Guardar [S]"},
        {"Discard", "Descartar"},
        {"Close  [Esc]", "Cerrar [Esc]"},
        {"Q / E  Tabs    Arrows  Select", "Q / E  Pestañas    Flechas  Elegir"},
        {"On", "Activado"},
        {"Off", "Desactivado"},
        {"Disabled", "Desactivado"},
        {"Internal resolution", "Resolución interna"},
        {"Fullscreen", "Pantalla completa"},
        {"Anti-aliasing", "Antialiasing"},
        {"Render at 1x to 6x or 8x the Wii's internal resolution. Higher values improve geometry edges and use more "
         "GPU memory. Output stays 16:9.",
         "Renderiza a 1x–6x u 8x la resolución interna de Wii. Los valores altos mejoran los bordes y consumen más "
         "memoria gráfica. La salida mantiene 16:9."},
        {"Start the next game session in borderless fullscreen. Alt+Enter still toggles the current window.",
         "Inicia la siguiente sesión en pantalla completa sin bordes. Alt+Enter permite cambiar la ventana actual."},
        {"Choose Off, FXAA, 4x MSAA, or both. Higher quality uses more GPU resources.",
         "Elige desactivado, FXAA, MSAA 4x o ambos. Una mayor calidad requiere más recursos gráficos."},
        {"Press an input...", "Pulsa un botón..."},
        {"Choose a gamepad or keyboard slot, then press a new input. Left / right selects the device. Gamepad bindings "
         "apply to all players; keyboard bindings apply to player 1.",
         "Elige una casilla del mando o teclado y pulsa la nueva entrada. Izquierda/derecha selecciona el dispositivo. "
         "El mando se configura para todos; el teclado, para el jugador 1."},
        {"Columns: Gamepad / Keyboard. R or west face button restores defaults. F1 keeps its Wii HOME action.",
         "Columnas: mando / teclado. R o el botón frontal izquierdo restaura los valores predeterminados. F1 conserva "
         "la función HOME de Wii."},
        {"Binding already in use", "Entrada ya asignada"},
        {"Assign a button", "Asignar un botón"},
        {"Release the input to continue.", "Suelta el botón para continuar."},
        {"Swap with: ", "Intercambiar con: "},
        {"Press a new input. Escape cancels. Timeout: 15s.", "Pulsa una entrada. Esc cancela. Límite: 15 s."},
        {"Swap  [Enter]", "Cambiar [Enter]"},
        {"Use Escape", "Asignar Escape"},
        {"Cancel  [Esc]", "Cancelar [Esc]"},
        {"Move up", "Arriba"},
        {"Move down", "Abajo"},
        {"Move left", "Izquierda"},
        {"Move right", "Derecha"},
        {"Jump / Confirm", "Saltar / Confirmar"},
        {"Yarn / Cancel", "Lana / Cancelar"},
        {"Pause / Plus", "Pausa / Plus"},
        {"Map / Minus", "Mapa / Minus"},
        {"Home", "Menú HOME"},
        {"Preview controller", "Mando de vista previa"},
        {"Controller tilt", "Inclinación del mando"},
        {"Reverse tilt", "Invertir inclinación"},
        {"Tilt sensitivity", "Sensibilidad de inclinación"},
        {"Pointer source", "Fuente del puntero"},
        {"Pointer sensitivity", "Sensibilidad del puntero"},
        {"Invert pointer X", "Invertir puntero X"},
        {"Invert pointer Y", "Invertir puntero Y"},
        {"Gyro deadzone", "Zona muerta del giroscopio"},
        {"Pointer stick deadzone", "Zona muerta del stick"},
        {"Keyboard motion", "Movimiento con teclado"},
        {"Calibrate gyro", "Calibrar giroscopio"},
        {"Recenter preview", "Centrar vista previa"},
        {"Reset motion settings", "Restablecer movimiento"},
        {"Mouse", "Ratón"},
        {"Gyroscope", "Giroscopio"},
        {"Right stick", "Stick derecho"},
        {"No controller", "Sin mando"},
        {"Cancel calibration", "Cancelar calibración"},
        {"Hold still for 2s", "Sin mover durante 2 s"},
        {"Sensors unavailable", "Sensores no disponibles"},
        {"Recenter", "Centrar"},
        {"Restore defaults", "Restablecer"},
        {"available", "disponible"},
        {"unavailable", "no disponible"},
        {"Accelerometer", "Acelerómetro"},
        {"No motion sensor data", "Sin datos de movimiento"},
        {"Live preview only. Game changes require a restart.",
         "Solo la vista previa es inmediata. El juego requiere reiniciarse."},
        {"Hold still...", "No muevas el mando..."},
        {"Calibration complete. Save to keep it.", "Calibración terminada. Guarda para conservarla."},
        {"Calibration complete. Save and restart to apply.",
         "Calibración terminada. Guarda y reinicia para aplicarla."},
        {"Calibration canceled; saved bias retained.", "Calibración cancelada; se conserva la anterior."},
        {"Choose a controller to preview and calibrate. This does not change player assignments. SDL must expose its "
         "motion sensors.",
         "Elige un mando para previsualizar y calibrar. No cambia la asignación de jugadores. SDL debe detectar sus "
         "sensores de movimiento."},
        {"Use gravity to emulate a sideways Wii Remote. Hold the gamepad normally. A controller without an "
         "accelerometer stays neutral.",
         "Usa la gravedad para simular un mando de Wii horizontal. Sujeta el mando normalmente. Sin acelerómetro, la "
         "inclinación permanece neutra."},
        {"Reverse the steering direction of controller tilt.", "Invierte la dirección de la inclinación del mando."},
        {"Scale controller tilt from 0.25 to 3.00. The preview line shows the draft value immediately.",
         "Ajusta la inclinación entre 0.25 y 3.00. La línea de vista previa muestra el cambio inmediatamente."},
        {"Choose mouse, gyroscope, right stick, or disabled. Gyroscope falls back to the mouse for player 1 when "
         "sensors are unavailable.",
         "Elige ratón, giroscopio, stick derecho o desactivado. Sin sensores, el giroscopio usa el ratón para el "
         "jugador 1."},
        {"Control gyro and right-stick aiming speed from 0.1 to 5.0. This does not affect the mouse.",
         "Ajusta la velocidad del giroscopio y stick derecho entre 0.1 y 5.0. No afecta al ratón."},
        {"Reverse horizontal gyro or right-stick aiming.",
         "Invierte el movimiento horizontal del giroscopio o stick derecho."},
        {"Reverse vertical gyro or right-stick aiming.",
         "Invierte el movimiento vertical del giroscopio o stick derecho."},
        {"Ignore small angular velocities from 0 to 0.100 rad/s. Increase this to reduce drift; calibrate first for a "
         "stationary bias.",
         "Ignora velocidades angulares pequeñas, entre 0 y 0.100 rad/s. Aumenta el valor para reducir la deriva; "
         "calibra primero el mando en reposo."},
        {"Ignore small right-stick movements, from 0 to 90%. This only affects pointer aiming, not movement or button "
         "bindings.",
         "Ignora movimientos pequeños del stick derecho, entre 0 y 90%. Solo afecta al puntero, no al movimiento del "
         "personaje ni a los botones."},
        {"Q / E tilt and R recenters for player 1. Right-stick click recenters in game. Disable this if helper keys "
         "overlap your bindings.",
         "Q/E inclinan y R centra el puntero del jugador 1. También puedes pulsar el stick derecho. Desactívalo si "
         "estas teclas coinciden con tus asignaciones."},
        {"Hold still for two seconds. Movement restarts the measurement. Calibration requires both gyro and "
         "accelerometer data. Leaving this page, losing focus or disconnecting cancels it. Save and restart to apply "
         "the result.",
         "Mantén el mando quieto dos segundos. Moverlo reinicia la medición. Se necesitan giroscopio y acelerómetro. "
         "Salir de esta página, perder el foco o desconectar cancela la calibración. Guarda y reinicia para "
         "aplicarla."},
        {"Center the preview dot. This preview uses a separate state and does not move the game's pointer.",
         "Centra el punto de vista previa. Su estado es independiente y no mueve el puntero del juego."},
        {"Reset only motion settings, including stored calibration. Graphics and button bindings are retained. Save "
         "and restart to apply.",
         "Restablece solo el movimiento, incluida la calibración. Conserva los gráficos y botones. Guarda y reinicia "
         "para aplicar."},
    };
    for (const auto &[key, value] : text)
        if (key == english)
            return value;
    return english;
}
} // namespace Kirby
