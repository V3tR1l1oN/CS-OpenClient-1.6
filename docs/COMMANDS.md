# CS OpenClient 1.6 — справочник команд и CVar

[← На главную](../README.md) · [Расширенный индекс регистраций](COMMAND_INDEX.md)

Значения ниже взяты из исходников проекта, а не из пользовательского `config.cfg`. Сохранённые настройки могут отличаться. Диапазоны — ограничения редактора/обработчика там, где они явно указаны; это не гарантия, что консоль отклонит любое значение за пределами диапазона. `cvarlist` и `cmdlist` показывают фактически зарегистрированные имена в запущенной сборке. Не все стандартные команды GoldSrc являются новыми разработками OpenClient.

## Радар — 15 CVar

Источники: [`cstrike/cl_dll/health.cpp`](../cstrike/cl_dll/health.cpp) · [`cstrike/common/SimpleRadar.h`](../cstrike/common/SimpleRadar.h) · [`GameUI/OptionsDialog.cpp`](../GameUI/OptionsDialog.cpp).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `cl_radar_size` | `140` | 90–190 | размер радара (внутренний масштаб) |
| `cl_radar_opacity` | `175` | 60–255 | непрозрачность |
| `cl_radar_range` | `2048` | 768–4096 | дальность в игровых единицах |
| `cl_radar_background` | `1186333` (`#121A1D`) | 0–16777215 | цвет фона |
| `cl_radar_outline` | `7439998` (`#71867E`) | 0–16777215 | цвет контура |
| `cl_radar_cone_color` | `8568544` (`#82BEE0`) | 0–16777215 | цвет сектора обзора |
| `cl_radar_cone` | `0` | 0 / 1 | показ сектора обзора |
| `cl_radar_cone_alpha` | `48` | 0–160 | непрозрачность сектора |
| `cl_radar_marker_scale` | `100` | 60–160 | масштаб меток (%) |
| `cl_radar_arrow_scale` | `100` | 60–160 | масштаб собственной стрелки (%) |
| `cl_radar_edge_scale` | `100` | 60–160 | масштаб стрелок края (%) |
| `cl_radar_team_t` | `16227406` (`#F79C4E`) | 0–16777215 | цвет T |
| `cl_radar_team_ct` | `6605047` (`#64C8F7`) | 0–16777215 | цвет CT |
| `cl_radar_enemy` | `16734300` (`#FF585C`) | 0–16777215 | цвет противников (доступных игровой логике) |
| `cl_radar_self` | `16251118` (`#F7F8EE`) | 0–16777215 | цвет собственной стрелки |

`drawradar` / `hideradar` — показать / скрыть радар. Цвета RGB задаются десятичным числом `R×65536 + G×256 + B` (например, белый — `16777215`).

## Прицел — 12 параметров редактора и 6 связанных CVar

Источники: [`cstrike/common/SimpleCrosshair.h`](../cstrike/common/SimpleCrosshair.h) · [`cstrike/cl_dll/ammo.cpp`](../cstrike/cl_dll/ammo.cpp) · [`GameUI/OptionsDialog.cpp`](../GameUI/OptionsDialog.cpp).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `cl_crosshair_shape` | `0` | 0–5 | форма: 0 классика, 1 T, 2 X, 3 точка, 4 кольцо, 5 скобки |
| `cl_crosshair_length` | `100` | 20–250 | длина линий (%) |
| `cl_crosshair_gap` | `0` | -12–35 | смещение зазора |
| `cl_crosshair_thickness` | `1` | 1–10 | толщина линий |
| `cl_crosshair_horizontal` | `100` | 0–200 | горизонтальный масштаб (%) |
| `cl_crosshair_vertical` | `100` | 0–200 | вертикальный масштаб (%) |
| `cl_crosshair_dot` | `0` | 0–16 | размер точки |
| `cl_crosshair_ring` | `10` | 4–30 | радиус кольца |
| `cl_crosshair_opacity` | `100` | 10–100 | непрозрачность (%) |
| `cl_crosshair_outline` | `0` | 0–5 | толщина обводки |
| `cl_crosshair_outline_opacity` | `100` | 0–100 | непрозрачность обводки (%) |
| `cl_crosshair_spread` | `100` | 0–200 | реакция на разброс (%) |
| `cl_crosshair_size` | `0` | auto / small / medium / large | базовый масштаб (0 = auto) |
| `cl_crosshair_color` | `50 250 50` | R G B | цвет прицела |
| `cl_crosshair_outline_color` | `0 0 0` | R G B | цвет обводки |
| `cl_crosshair_translucent` | `1` | 0 / 1 | режим полупрозрачности |
| `cl_dynamiccrosshair` | `1` | 0 / 1 | динамический прицел |
| `cl_observercrosshair` | `1` | 0 / 1 | прицел наблюдателя |

## Чат — 27 параметров и 10 цветов

Источники: [`cstrike/common/ChatAppearance.h`](../cstrike/common/ChatAppearance.h) · [`cstrike/cl_dll/saytext.cpp`](../cstrike/cl_dll/saytext.cpp) · [`GameUI/ChatOptions.h`](../GameUI/ChatOptions.h).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `hud_saytext_internal` | `1` | 0–1 | показ чата |
| `cl_chat_size` | `18` | 12–32 | размер шрифта |
| `cl_chat_width` | `100` | 30–100 | ширина (%) |
| `cl_chat_lines` | `5` | 2–10 | число строк |
| `hud_saytext_time` | `5` | 2–30 | время показа (сек.) |
| `cl_chat_x` | `0` | 0–35 | сдвиг вправо (%) |
| `cl_chat_y` | `0` | 0–55 | сдвиг вверх (%) |
| `cl_chat_spacing` | `2` | 0–10 | интервал строк |
| `cl_chat_background_opacity` | `0` | 0–220 | непрозрачность фона (alpha) |
| `cl_chat_shadow` | `1` | 0–1 | тень |
| `cl_chat_bold` | `1` | 0–1 | жирный текст |
| `cl_chat_teamcolors` | `1` | 0–1 | цвета команд |
| `cl_chat_font` | `0` | 0–2 | шрифт: 0 Tahoma, 1 Consolas, 2 Verdana |
| `cl_chat_padding` | `5` | 0–16 | отступы |
| `cl_chat_border` | `0` | 0–4 | толщина рамки |
| `cl_chat_shadow_offset` | `1` | 1–4 | смещение тени |
| `cl_chat_outline` | `0` | 0–2 | толщина обводки |
| `cl_chat_timestamps` | `0` | 0–1 | время сообщений |
| `cl_chat_server_messages` | `1` | 0–1 | серверные сообщения |
| `cl_chat_compact_background` | `0` | 0–1 | компактная подложка |
| `cl_chat_expire_individually` | `1` | 0–1 | отдельный таймер каждой строки |
| `cl_chat_hide_on_tab` | `1` | 0–1 | скрыть при TAB |
| `cl_chat_newest_first` | `0` | 0–1 | новые сообщения сверху |
| `cl_chat_border_opacity` | `145` | 0–255 | непрозрачность рамки (alpha) |
| `cl_chat_allies_only` | `0` | 0–1 | только своя команда |
| `cl_chat_hide_spectators` | `0` | 0–1 | скрыть наблюдателей |
| `cl_chat_message_sound` | `0` | 0–1 | звук нового сообщения |

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `cl_chat_text` | `15132390` / `#E6E6E6` | 0–16777215 | текст |
| `cl_chat_t` | `16736352` / `#FF6060` | 0–16777215 | T |
| `cl_chat_ct` | `7387903` / `#70BAFF` | 0–16777215 | CT |
| `cl_chat_spec` | `13421772` / `#CCCCCC` | 0–16777215 | наблюдатели |
| `cl_chat_location` | `5888398` / `#59D98E` | 0–16777215 | локация |
| `cl_chat_background` | `1120547` / `#111923` | 0–16777215 | фон |
| `cl_chat_border_color` | `6850460` / `#68879C` | 0–16777215 | рамка |
| `cl_chat_shadow_color` | `0` / `#000000` | 0–16777215 | тень |
| `cl_chat_outline_color` | `0` / `#000000` | 0–16777215 | обводка |
| `cl_chat_timestamp_color` | `10793920` / `#A4B3C0` | 0–16777215 | время |

## Консоль — 19 цветов и 7 параметров

Источники: [`GameUI/ConsoleAppearance.h`](../GameUI/ConsoleAppearance.h) · [`engine/console.cpp`](../engine/console.cpp) · [`GameUI/GameConsoleDialog.cpp`](../GameUI/GameConsoleDialog.cpp).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `con_ui_frame` | `default` | RGB 0–16777215 / default | рамка |
| `con_ui_title` | `default` | RGB 0–16777215 / default | заголовок |
| `con_ui_background` | `default` | RGB 0–16777215 / default | фон вывода |
| `con_ui_text` | `default` | RGB 0–16777215 / default | текст вывода |
| `con_ui_debug` | `default` | RGB 0–16777215 / default | отладочный текст |
| `con_ui_input_background` | `default` | RGB 0–16777215 / default | фон ввода |
| `con_ui_input_text` | `default` | RGB 0–16777215 / default | текст ввода |
| `con_ui_close_glyph` | `default` | RGB 0–16777215 / default | крестик |
| `con_ui_close_fill` | `default` | RGB 0–16777215 / default | фон крестика |
| `con_ui_resize_grip` | `default` | RGB 0–16777215 / default | угол изменения размера |
| `con_ui_scroll_track` | `default` | RGB 0–16777215 / default | дорожка прокрутки |
| `con_ui_scroll_thumb` | `default` | RGB 0–16777215 / default | ползунок |
| `con_ui_submit_fill` | `default` | RGB 0–16777215 / default | фон кнопки подтверждения |
| `con_ui_submit_text` | `default` | RGB 0–16777215 / default | текст кнопки подтверждения |
| `con_ui_caret` | `default` | RGB 0–16777215 / default | каретка |
| `con_ui_selection` | `default` | RGB 0–16777215 / default | фон выделения |
| `con_ui_selection_text` | `default` | RGB 0–16777215 / default | текст выделения |
| `con_ui_suggestion_fill` | `default` | RGB 0–16777215 / default | фон подсказки |
| `con_ui_suggestion_text` | `default` | RGB 0–16777215 / default | текст подсказки |

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `con_ui_opacity` | `100` | 40–100 | непрозрачность (%) |
| `con_ui_fontsize` | `0` | -2–8 | смещение размера шрифта |
| `con_mono` | `0` | 0–1 | моноширинный шрифт |
| `con_ui_scroll_width` | `18` | 12–24 | ширина прокрутки |
| `con_ui_scrollback` | `1` | 0–1 | история прокрутки |
| `con_ui_suggestions` | `1` | 0–1 | автоподсказки |
| `con_ui_echo` | `1` | 0–1 | эхо команд |

## Звук — 21 регулятор

Источники: [`common/SoundMix.h`](../common/SoundMix.h) · [`engine/snd_dma.cpp`](../engine/snd_dma.cpp) · [`GameUI/OptionsSubAudio.cpp`](../GameUI/OptionsSubAudio.cpp).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `snd_mix_steps` | `1.2` | 0–1.5 | чужие шаги |
| `snd_mix_ownsteps` | `1` | 0–1.5 | свои шаги |
| `snd_mix_automatic` | `1` | 0–1.0 | автоматы и пулемёты |
| `snd_mix_pistols` | `1` | 0–1.0 | пистолеты |
| `snd_mix_snipers` | `1` | 0–1.0 | снайперские винтовки |
| `snd_mix_shotguns` | `1` | 0–1.0 | дробовики |
| `snd_mix_grenades` | `1` | 0–1.0 | гранаты |
| `snd_mix_bomb` | `1` | 0–1.0 | бомба |
| `snd_mix_equipment` | `1` | 0–1.0 | снаряжение |
| `snd_mix_impacts` | `1` | 0–1.0 | попадания и рикошеты |
| `snd_mix_ambience` | `1` | 0–1.0 | фон карты |
| `snd_mix_radio` | `1` | 0–1.0 | радио |
| `snd_mix_other` | `1` | 0–1.0 | прочие звуки |
| `snd_steps_stereo` | `1.25` | 0–1.5 | стереоширина шагов |
| `snd_room_mix` | `1` | 0–1.0 | отражения |
| `snd_mix_steps_t` | `1` | 0–1.5 | шаги T |
| `snd_mix_steps_ct` | `1` | 0–1.5 | шаги CT |
| `snd_mix_steps_teammates` | `1` | 0–1.0 | шаги союзников |
| `snd_headphone_spatial` | `1` | 0–1.0 | пространственный режим наушников |
| `snd_wall_occlusion` | `1` | 0–1.0 | приглушение за геометрией |
| `snd_gunfire_compression` | `0.75` | 0–1.0 | сглаживание пиков стрельбы |

`snd_set_quality 0/1/2` — выбор качества (Классика / Стандарт / Плавное аудио); сохраняется в `sound_quality.txt`. `snd_quality` — внутреннее состояние, исходное значение `-1` (используется `hisound` до выбора). `voice_debug 1` — диагностический вывод голоса. Для обычной настройки используйте меню звука.

## Профиль, TAB и фильтры

Источники: [`engine/host_cmd.cpp`](../engine/host_cmd.cpp) · [`cstrike/cl_dll/hud.cpp`](../cstrike/cl_dll/hud.cpp) · [`cstrike/cl_dll/VGUI/cstrikeclientscoreboard.cpp`](../cstrike/cl_dll/VGUI/cstrikeclientscoreboard.cpp) · [`engine/cl_parsefn.cpp`](../engine/cl_parsefn.cpp).

| Переменная | По умолчанию | Диапазон / значения | Назначение |
| --- | --- | --- | --- |
| `cl_avatar` | `0` | 0–14 | 0 авто; 1 T; 2 CT; 3–8 T1–T6; 9–14 CT1–CT6 |
| `scoreboard_showavatars` | `1` | 0 / 1 | аватары |
| `scoreboard_showhealth` | `1` | 0 / 1 | HP при наличии данных |
| `scoreboard_showmoney` | `1` | 0 / 1 | деньги при наличии данных |
| `scoreboard_shortheaders` | `0` | 0 / 1 | короткие заголовки |
| `cl_hide_server_hud` | `0` | 0 / 1 | скрывать серверный HUD |
| `cl_hide_server_center` | `0` | 0 / 1 | скрывать центральные сообщения |
| `cl_hide_server_motd` | `0` | 0 / 1 | скрывать MOTD |
| `cl_filterstuffcmd` | `0` | 0 / 1 | дополнительная фильтрация сетевых команд |
| `cl_chat_server_messages` | `1` | 0 / 1 | серверные сообщения в чате |
| `cl_logofile` | `lambda` | имя граффити | выбор граффити |
| `cl_logocolor` | `orange` | имя цвета | цвет граффити |

`avatar` без аргумента выводит текущий выбор. `avatar 0–14` изменяет `cl_avatar`; Steam-аватар имеет приоритет при доступности.

## Графика, ввод, сеть и диагностика

Источники: [`engine/gl_vidnt.cpp`](../engine/gl_vidnt.cpp) · [`engine/gl_rmisc.cpp`](../engine/gl_rmisc.cpp) · [`engine/gl_draw.cpp`](../engine/gl_draw.cpp) · [`engine/cl_main.cpp`](../engine/cl_main.cpp) · [`engine/cl_extrap.cpp`](../engine/cl_extrap.cpp) · [`engine/host.cpp`](../engine/host.cpp).

| CVar | По умолчанию | Назначение |
| --- | --- | --- |
| `gl_vsync` | `1` | вертикальная синхронизация |
| `gl_lowlatency` | `0` | опциональная настройка низкой задержки |
| `gl_lowlatency_minslop_ms` | `2` | нижний временной запас, мс |
| `gl_lowlatency_maxslop_ms` | `5` | верхний временной запас, мс |
| `gl_lowlatency_debugoutput` | `0` | вывод диагностики задержки |
| `gl_widescreen_yfov` | `1` | широкоформатный FOV |
| `gl_use_shaders` | `1` | шейдеры |
| `gl_studio_batch` | `1` | пакетная отрисовка студийных моделей |
| `gl_reduce_shader_changes` | `1` | сокращение смен шейдеров |
| `gl_texturemode` | `GL_LINEAR_MIPMAP_LINEAR` | фильтрация текстур |
| `gl_ansio` | `16` | анизотропная фильтрация (именно ansio в коде) |
| `r_prefertexturefiltering` | `1` | предпочтение фильтрации текстур |
| `m_rawinput` | `0` | прямой ввод мыши |
| `cl_mousegrab` | `1` | захват мыши |
| `fps_max` | `100.0` | ограничитель FPS |
| `fps_override` | `0` | разрешение повышенного лимита FPS |
| `ex_interp` | `0.1` | интерполяция; 0 — авто |
| `cl_cmdrate` | `60` | частота отправки команд |
| `cl_updaterate` | `60` | запрашиваемая частота обновлений |
| `rate` | `30000` | лимит сетевого потока |
| `cl_cmdbackup` | `2` | резерв команд |
| `cl_lw` | `1` | локальное предсказание оружия |
| `cl_lc` | `1` | компенсация задержки |
| `cl_fixmodelinterpolationartifacts` | `1` | коррекция артефактов интерполяции моделей |
| `cl_download_ingame` | `1` | загрузки во время игры |
| `cl_allowdownload` | `1` | разрешение загрузок |
| `cl_allowupload` | `1` | разрешение выгрузок |
| `cl_showfps` | `0` | показ FPS |
| `fs_startup_timings` | `0` | диагностика времени запуска |
| `fs_lazy_precache` | `0` | отложенное предварительное кэширование |
| `fs_precache_timings` | `0` | диагностика времени precache |
| `fs_perf_warnings` | `0` | предупреждения файловой подсистемы |

| Команда | Назначение |
| --- | --- |
| `perftrace_start` | Начать трассировку производительности. |
| `perftrace_stop` | Завершить трассировку и записать `cs16-perf-*.csv` в рабочий каталог. |
| `gl_reloadshaders` | Перезагрузить шейдеры. |
| `record <имя>` / `stop` | Запись / остановка демо. |
| `playdemo <имя>` / `viewdemo <имя>` | Воспроизведение / просмотр демо. |
| `timedemo <имя>` | Тест воспроизведения демо. |
| `cvarlist` / `cmdlist` | Списки переменных и команд текущей сборки. |

Частота обмена с сервером и результат предсказания зависят от условий сети и серверных ограничений. Это справочник, а не рекомендация выставлять максимум.

## Локальная игра и боты

[`cstrike/bot.cfg`](../cstrike/bot.cfg) · [`cstrike/dlls/bot/cs_bot_init.cpp`](../cstrike/dlls/bot/cs_bot_init.cpp) · [`cstrike/dlls/bot/cs_bot_manager.cpp`](../cstrike/dlls/bot/cs_bot_manager.cpp).

`exec bot.cfg` устанавливает `bot_quota 4`, `bot_difficulty 1`, `bot_join_after_player 0` и остальные параметры из комплектного файла. Действует на локальном/собственном сервере с соответствующим `mp.dll`.

| CVar | В коде | В bot.cfg | Назначение |
| --- | --- | --- | --- |
| `bot_traceview` | `0` | — | служебная настройка ботов |
| `bot_stop` | `0` | `0` | остановка ботов |
| `bot_show_nav` | `0` | — | служебная настройка ботов |
| `bot_show_danger` | `0` | — | служебная настройка ботов |
| `bot_nav_edit` | `0` | — | режим редактирования навигации |
| `bot_nav_zdraw` | `4` | — | служебная настройка ботов |
| `bot_walk` | `0` | `0` | пешее движение |
| `bot_difficulty` | `0` | `1` | сложность |
| `bot_debug` | `0` | — | служебная настройка ботов |
| `bot_quicksave` | `0` | — | служебная настройка ботов |
| `bot_quota` | `0` | `4` | число ботов |
| `bot_quota_match` | `0` | `0` | множитель к числу людей |
| `bot_prefix` | `""` | `""` | префикс имени |
| `bot_allow_rogues` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_pistols` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_shotguns` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_sub_machine_guns` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_rifles` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_machine_guns` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_grenades` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_snipers` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_allow_shield` | `1` | `1` | разрешение категории / служебная настройка ботов |
| `bot_join_team` | `any` | `any` | команда |
| `bot_join_after_player` | `1` | `0` | ожидание человека |
| `bot_auto_vacate` | `1` | `1` | освобождение слота для человека |
| `bot_zombie` | `0` | — | служебная настройка ботов |
| `bot_defer_to_human` | `0` | — | служебная настройка ботов |
| `bot_chatter` | `normal` | `normal` | режим радио/чата |
| `bot_profile_db` | `BotProfile.db` | — | база профилей |

Основные серверные команды: `bot_add`, `bot_add_t`, `bot_add_ct`, `bot_kill`, `bot_kick`; ограничение вооружения — `bot_knives_only`, `bot_pistols_only`, `bot_snipers_only`, `bot_all_weapons`.

Редактор навигации и служебные команды (регистрация в исходниках; не все являются самостоятельными игровыми действиями):

`bot_nav_delete`, `bot_nav_split`, `bot_nav_merge`, `bot_nav_mark`, `bot_nav_begin_area`, `bot_nav_end_area`, `bot_nav_connect`, `bot_nav_disconnect`, `bot_nav_splice`, `bot_nav_crouch`, `bot_nav_jump`, `bot_nav_precise`, `bot_nav_no_jump`, `bot_nav_analyze`, `bot_nav_strip`, `bot_nav_save`, `bot_nav_load`, `bot_nav_use_place`, `bot_nav_place_floodfill`, `bot_nav_place_pick`, `bot_nav_toggle_place_mode`, `bot_nav_toggle_place_painting`, `bot_nav_mark_unnamed`, `bot_nav_warp`, `bot_nav_corner_select`, `bot_nav_corner_raise`, `bot_nav_corner_lower`, `bot_nav_check_consistency`.

## Steam — параметры запуска, не CVar

[`steam_backend/src/backend_manager.cpp`](../steam_backend/src/backend_manager.cpp)

`CS16_STEAM_MODE=auto|steam|offline` — переменная окружения. Альтернатива: файл `cs16_steam_mode.txt` в рабочем каталоге, первая строка `auto`, `steam` или `offline`. Переменная окружения проверяется первой.
