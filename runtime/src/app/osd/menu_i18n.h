// SPDX-License-Identifier: GPL-3.0-only
// OSD translation catalog. Keep English keys identical to the page text.
// All three languages belong here; language names are native names.
#pragma once
#include "translations.h"

namespace Kirby::Osd::I18n {
inline constexpr Entry kEntries[]{
    {"A CJK system font is required for Chinese; English is used when it is unavailable.",
     "中文需要系统安装中日韩字体；缺少字体时使用英语。",
     "El chino necesita una fuente CJK instalada. Si no está disponible, se utiliza el inglés."},
    {"Accelerometer", "加速度计", "Acelerómetro"},
    {"Adjust the complete game mix from 0 to 100%. Set 0% to mute. Drag the slider, or use left/right for 1% steps. "
     "Save and restart the game to apply.",
     "调整整个游戏的音量，范围为 0 至 100%，0% 为静音。拖动滑条，或用左右方向键按 1% 调整。保存并重启游戏后生效。",
     "Ajusta todo el audio entre 0 y 100%. El 0% silencia el juego. Arrastra el control o usa izquierda/derecha para "
     "pasos del 1%. Guarda y reinicia para aplicar."},
    {"Anti-aliasing", "抗锯齿", "Antialiasing"},
    {"Assign a button", "设置按键", "Asignar un botón"},
    {"BASIC SETTINGS", "基本设置", "AJUSTES GENERALES"},
    {"BUTTON BINDINGS", "按键映射", "ASIGNACIÓN DE BOTONES"},
    {"Basic", "基本", "General"},
    {"Binding already in use", "按键已被占用", "Entrada ya asignada"},
    {"Calibrate gyro", "陀螺仪校准", "Calibrar giroscopio"},
    {"Calibration canceled; saved bias retained.", "校准已取消，保留原有校准值。",
     "Calibración cancelada; se conserva la anterior."},
    {"Calibration complete. Save and restart to apply.", "校准完成，保存并重启游戏后生效。",
     "Calibración terminada. Guarda y reinicia para aplicarla."},
    {"Calibration complete. Save to keep it.", "校准完成，请保存设置。",
     "Calibración terminada. Guarda para conservarla."},
    {"Cancel  [Esc]", "取消  [Esc]", "Cancelar [Esc]"},
    {"Cancel calibration", "取消校准", "Cancelar calibración"},
    {"Center the preview dot. This preview uses a separate state and does not move the game's pointer.",
     "将预览光点移回中心。预览使用独立状态，不会改变游戏中的指针位置。",
     "Centra el punto de vista previa. Su estado es independiente y no mueve el puntero del juego."},
    {"Changes apply after restart. Close saves your edits.", "重启游戏后生效，关闭菜单时保存修改。",
     "Se aplica al reiniciar. Cerrar guarda los cambios."},
    {"Choose Off, FXAA, 4x MSAA, or both. Higher quality uses more GPU resources.",
     "可选择关闭、FXAA、4x MSAA，或组合使用。更高画质会使用更多 GPU 资源。",
     "Elige desactivado, FXAA, MSAA 4x o ambos. Una mayor calidad requiere más recursos gráficos."},
    {"Choose a controller to preview and calibrate. This does not change player assignments. SDL must expose its "
     "motion sensors.",
     "选择用于预览和校准的手柄，不改变游戏中的玩家分配。SDL 需要能够读取手柄的体感传感器。",
     "Elige un mando para previsualizar y calibrar. No cambia la asignación de jugadores. SDL debe detectar sus "
     "sensores de movimiento."},
    {"Choose a gamepad or keyboard slot, then press a new input. Left / right selects the device. Gamepad bindings "
     "apply to all players; keyboard bindings apply to player 1.",
     "选择手柄或键盘栏，再按下新按键。左右方向键切换设备栏。手柄映射适用于所有玩家，键盘适用于玩家 1。",
     "Elige una casilla del mando o teclado y pulsa la nueva entrada. Izquierda/derecha selecciona el dispositivo. El "
     "mando se configura para todos; el teclado, para el jugador 1."},
    {"Choose mouse, gyroscope, right stick, or disabled. Gyroscope falls back to the mouse for player 1 when sensors "
     "are unavailable.",
     "可选择鼠标、陀螺仪、右摇杆或关闭。陀螺仪不可用时，玩家 1 的指针自动回退到鼠标。",
     "Elige ratón, giroscopio, stick derecho o desactivado. Sin sensores, el giroscopio usa el ratón para el jugador "
     "1."},
    {"Close  [Esc]", "关闭  [Esc]", "Cerrar [Esc]"},
    {"Columns: Gamepad / Keyboard. R or west face button restores defaults. F1 keeps its Wii HOME action.",
     "左栏：手柄；右栏：键盘。R 或手柄西侧键恢复默认。F1 保留 Wii HOME 功能。",
     "Columnas: mando / teclado. R o el botón frontal izquierdo restaura los valores predeterminados. F1 conserva la "
     "función HOME de Wii."},
    {"Control gyro and right-stick aiming speed from 0.1 to 5.0. This does not affect the mouse.",
     "调整陀螺仪和右摇杆的指针速度，范围为 0.1 至 5.0。不影响鼠标。",
     "Ajusta la velocidad del giroscopio y stick derecho entre 0.1 y 5.0. No afecta al ratón."},
    {"Controller tilt", "手柄倾斜", "Inclinación del mando"},
    {"Controls", "按键", "Controles"},
    {"Could not save the interface language.", "无法保存界面语言。", "No se pudo guardar el idioma de la interfaz."},
    {"DISPLAY", "显示设置", "IMAGEN"},
    {"Disabled", "关闭", "Desactivado"},
    {"Discard", "放弃修改", "Descartar"},
    {"Finish or cancel calibration before saving.", "请完成或取消校准后再保存。",
     "Termina o cancela la calibración antes de guardar."},
    {"Fullscreen", "全屏", "Pantalla completa"},
    {"Game Language", "游戏语言", "Idioma del juego"},
    {"Game continues behind this menu.", "菜单打开时，游戏仍在运行。",
     "El juego continúa mientras este menú está abierto."},
    {"Game settings apply after restarting. Interface language changes immediately. Settings are shared with the Qt "
     "launcher.",
     "游戏设置在重启后生效，界面语言立即切换。与 Qt 启动器共用同一套设置。",
     "Los ajustes del juego se aplican al reiniciar. El idioma de la interfaz cambia inmediatamente. Los ajustes se "
     "comparten con el launcher Qt."},
    {"Graphics", "画面", "Imagen"},
    {"Gyro deadzone", "陀螺仪死区", "Zona muerta del giroscopio"},
    {"Gyroscope", "陀螺仪", "Giroscopio"},
    {"Hold still for 2s", "静止两秒", "Sin mover durante 2 s"},
    {"Hold still for two seconds. Movement restarts the measurement. Calibration requires both gyro and accelerometer "
     "data. Leaving this page, losing focus or disconnecting cancels it. Save and restart to apply the result.",
     "保持手柄静止两秒，移动会重新计时。校准需要陀螺仪和加速度计数据。离开此页、失去焦点或断开手柄会取消校准。完成后保"
     "存，重启游戏生效。",
     "Mantén el mando quieto dos segundos. Moverlo reinicia la medición. Se necesitan giroscopio y acelerómetro. Salir "
     "de esta página, perder el foco o desconectar cancela la calibración. Guarda y reinicia para aplicarla."},
    {"Hold still...", "请保持静止...", "No muevas el mando..."},
    {"Home", "HOME 菜单", "Menú HOME"},
    {"Ignore small angular velocities from 0 to 0.100 rad/s. Increase this to reduce drift; calibrate first for a "
     "stationary bias.",
     "忽略微小的角速度，范围为 0 至 0.100 弧度/秒。提高死区可减少漂移；建议先校准静止偏差。",
     "Ignora velocidades angulares pequeñas, entre 0 y 0.100 rad/s. Aumenta el valor para reducir la deriva; calibra "
     "primero el mando en reposo."},
    {"Ignore small right-stick movements, from 0 to 90%. This only affects pointer aiming, not movement or button "
     "bindings.",
     "忽略右摇杆的小幅移动，范围为 0 至 90%。只影响指针，不影响角色移动或按键映射。",
     "Ignora movimientos pequeños del stick derecho, entre 0 y 90%. Solo afecta al puntero, no al movimiento del "
     "personaje ni a los botones."},
    {"Internal resolution", "内部分辨率", "Resolución interna"},
    {"Invert pointer X", "反转指针 X", "Invertir puntero X"},
    {"Invert pointer Y", "反转指针 Y", "Invertir puntero Y"},
    {"Jump / Confirm", "跳跃 / 确认", "Saltar / Confirmar"},
    {"Keyboard motion", "键盘体感", "Movimiento con teclado"},
    {"Launcher (OSD) Language", "启动器（OSD）语言", "Idioma del launcher (OSD)"},
    {"Live preview only. Game changes require a restart.", "仅预览即时更新，游戏设置重启后生效。",
     "Solo la vista previa es inmediata. El juego requiere reiniciarse."},
    {"MOTION CONTROLS", "倾斜与陀螺仪", "INCLINACIÓN Y GIROSCOPIO"},
    {"Map / Minus", "地图 / Minus", "Mapa / Minus"},
    {"Master volume", "主音量", "Volumen general"},
    {"Motion", "体感", "Movimiento"},
    {"Mouse", "鼠标", "Ratón"},
    {"Move down", "向下", "Abajo"},
    {"Move left", "向左", "Izquierda"},
    {"Move right", "向右", "Derecha"},
    {"Move up", "向上", "Arriba"},
    {"No controller", "未连接手柄", "Sin mando"},
    {"No motion sensor data", "暂无体感数据", "Sin datos de movimiento"},
    {"Off", "关闭", "Desactivado"},
    {"On", "开启", "Activado"},
    {"Pause / Plus", "暂停 / Plus", "Pausa / Plus"},
    {"Pointer sensitivity", "指针灵敏度", "Sensibilidad del puntero"},
    {"Pointer source", "指针来源", "Fuente del puntero"},
    {"Pointer stick deadzone", "指针摇杆死区", "Zona muerta del stick"},
    {"Press a new input. Escape cancels. Timeout: 15s.", "请按下新按键。Esc 取消，15 秒后自动取消。",
     "Pulsa una entrada. Esc cancela. Límite: 15 s."},
    {"Press an input...", "请按下按键...", "Pulsa un botón..."},
    {"Preview controller", "预览手柄", "Mando de vista previa"},
    {"Q / E  Tabs    Arrows  Select", "Q / E  标签页    方向键  选择", "Q / E  Pestañas    Flechas  Elegir"},
    {"Q / E tilt and R recenters for player 1. Right-stick click recenters in game. Disable this if helper keys "
     "overlap your bindings.",
     "玩家 1 可用 Q / E 倾斜，R 居中。游戏中也可按下右摇杆居中。若与自定义按键冲突，可关闭键盘体感。",
     "Q/E inclinan y R centra el puntero del jugador 1. También puedes pulsar el stick derecho. Desactívalo si estas "
     "teclas coinciden con tus asignaciones."},
    {"Recenter", "居中", "Centrar"},
    {"Recenter preview", "预览居中", "Centrar vista previa"},
    {"Release the input to continue.", "请先松开按键，再继续操作。", "Suelta el botón para continuar."},
    {"Render at 1x to 6x or 8x the Wii's internal resolution. Higher values improve geometry edges and use more GPU "
     "memory. Output stays 16:9.",
     "选择 Wii 内部分辨率的 1 至 6 倍或 8 倍。更高的倍率可改善边缘细节，同时占用更多显存。画面保持 16:9。",
     "Renderiza a 1x–6x u 8x la resolución interna de Wii. Los valores altos mejoran los bordes y consumen más memoria "
     "gráfica. La salida mantiene 16:9."},
    {"Reset motion settings", "恢复体感默认", "Restablecer movimiento"},
    {"Reset only motion settings, including stored calibration. Graphics and button bindings are retained. Save and "
     "restart to apply.",
     "只恢复体感设置，并清除保存的校准数据。保留画面和按键设置。保存并重启游戏后生效。",
     "Restablece solo el movimiento, incluida la calibración. Conserva los gráficos y botones. Guarda y reinicia para "
     "aplicar."},
    {"Restore defaults", "恢复默认", "Restablecer"},
    {"Reverse horizontal gyro or right-stick aiming.", "反转陀螺仪或右摇杆指针的水平方向。",
     "Invierte el movimiento horizontal del giroscopio o stick derecho."},
    {"Reverse the steering direction of controller tilt.", "反转手柄倾斜的操作方向。",
     "Invierte la dirección de la inclinación del mando."},
    {"Reverse tilt", "反转倾斜", "Invertir inclinación"},
    {"Reverse vertical gyro or right-stick aiming.", "反转陀螺仪或右摇杆指针的垂直方向。",
     "Invierte el movimiento vertical del giroscopio o stick derecho."},
    {"Right stick", "右摇杆", "Stick derecho"},
    {"SETTINGS", "设置说明", "INFORMACIÓN"},
    {"Save  [S]", "保存  [S]", "Guardar [S]"},
    {"Saved. Changes apply after restarting the game.", "已保存，重启游戏后生效。",
     "Guardado. Los cambios se aplican al reiniciar el juego."},
    {"Scale controller tilt from 0.25 to 3.00. The preview line shows the draft value immediately.",
     "倾斜灵敏度范围为 0.25 至 3.00。预览线会立即反映正在编辑的数值。",
     "Ajusta la inclinación entre 0.25 y 3.00. La línea de vista previa muestra el cambio inmediatamente."},
    {"Select the Qt launcher and OSD language. This preference is saved immediately, including when other edits are "
     "discarded. The open launcher reloads it after the game exits.",
     "选择 Qt 启动器和 OSD 的界面语言。选择后立即保存，不受其他设置的放弃操作影响。已打开的启动器会在退出游戏后同步。",
     "Elige el idioma del launcher Qt y del OSD. Se guarda inmediatamente, aunque descartes otros cambios. El launcher "
     "abierto lo sincroniza al salir del juego."},
    {"Select the game's language: English, French or Spanish, as supported by the USA disc. Applies on the next game "
     "launch.",
     "选择游戏语言：美版光盘支持英语、法语和西班牙语。下次启动游戏时生效。",
     "Elige el idioma del juego: inglés, francés o español, disponibles en el disco de EE. UU. Se aplica al reiniciar "
     "el juego."},
    {"Sensors unavailable", "传感器不可用", "Sensores no disponibles"},
    {"Start the next game session in borderless fullscreen. Alt+Enter still toggles the current window.",
     "下次启动时使用无边框全屏。Alt+Enter 仍可切换当前窗口。",
     "Inicia la siguiente sesión en pantalla completa sin bordes. Alt+Enter permite cambiar la ventana actual."},
    {"Swap  [Enter]", "交换  [Enter]", "Cambiar [Enter]"},
    {"Swap with: ", "交换映射： ", "Intercambiar con: "},
    {"Tilt sensitivity", "倾斜灵敏度", "Sensibilidad de inclinación"},
    {"Use Escape", "绑定 Escape", "Asignar Escape"},
    {"Use gravity to emulate a sideways Wii Remote. Hold the gamepad normally. A controller without an accelerometer "
     "stays neutral.",
     "使用重力模拟横握的 Wii 遥控器。正常握持手柄即可；没有加速度计的手柄不会产生倾斜输入。",
     "Usa la gravedad para simular un mando de Wii horizontal. Sujeta el mando normalmente. Sin acelerómetro, la "
     "inclinación permanece neutra."},
    {"Wii A", "Wii A", "Wii A"},
    {"Wii B", "Wii B", "Wii B"},
    {"Yarn / Cancel", "毛线 / 返回", "Lana / Cancelar"},
    {"available", "可用", "disponible"},
    {"unavailable", "不可用", "no disponible"},
};
inline constexpr LanguageInfo kLanguages[]{
    {Launcher::Language::Chinese, "zh-CN", "简体中文", "Chinese (Simplified)"},
    {Launcher::Language::English, "en", "English", "English"},
    {Launcher::Language::Spanish, "es", "Español", "Español"},
};
inline constexpr const char *kGameLanguageNames[]{"English", "Français", "Español"};
} // namespace Kirby::Osd::I18n
