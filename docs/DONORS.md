# Перенос UI из линейки Glad

Проверенные исходники, ссылки закреплены на ревизиях:

- [GladTranslate · src/qml](https://github.com/gladskikhda/GladTranslate/tree/554764fee59463bf70e86decc3e4685e2943bb5e/src/qml) — основной донор для общих элементов (локально: `/Users/gladskikh/Documents/GitHub/GladTranslate`).
- [GladOCR · src/qml](https://github.com/gladskikhda/GladOCR/tree/d3c9d4fdba4748b512d29a958222168f8eacbb95/src/qml) — просмотр изображений, миниатюры, подтверждения (локально: `/Users/gladskikh/Documents/GitHub/GladOCR`).

Оба `LICENSE` содержат GNU GPL v3.0; в `GladMediaGen` файл `LICENSE` (GNU GPL v3.0) восстановлен. Это инструменты одного набора.

**Ворота D2 (accepted, 2026-12-29):** владелец разрешил прямой перенос перечисленных файлов из `GladTranslate` и `GladOCR` в рамках `G03` (и `SecretStore*` в `G09`) с обновлением закреплённых SHA до текущих `HEAD` (`554764fe` и `d3c9d4fd`). Обязательно сохранять `LICENSE`, лицензионные заголовки и заполнять ведомость происхождения в `THIRD_PARTY_NOTICES.md` (включая `lucide-static v0.553.0 - ISC` для UI SVG-иконок). Впоследствии общие элементы интерфейса линейки Glad планируется вынести в отдельный проект — при переносе в `G03` сохранять чистое отделение общих компонентов (`Common/`, `Theme.qml`) от доменной логики `GladMediaGen`.

## Что переносить

Пути в таблице указаны относительно `src/qml` соответствующего репозитория.

| Назначение | Исходник | Действие |
|---|---|---|
| Палитра, шрифты, отступы | GladTranslate: `Theme.qml` | Перенести singleton; обеспечить `UiController.dark` и `language`; проверить остальные зависимости при сборке |
| Стандартные контролы | GladTranslate: `Common/LLOButton.qml`, `LLOLabel.qml`, `LLOComboBox.qml`, `LLOSpinBox.qml`, `LLOCheckBox.qml`, `LLORadioButton.qml` | Использовать после смены импорта; в `LLOButton` у двух ревизий отличие только в импорте |
| Иконки и кнопки | GladTranslate: `Common/Icon.qml`, `Common/IconToolButton.qml`, `Common/DialogButtons.qml` | Установить ресурсы, проверить disabled/hover/focus |
| Параметры | GladTranslate: `Common/SettingsSurface.qml`, `Common/SettingsFooter.qml`, `Common/SecretKeyField.qml`, `Common/ParamsTableEditor.qml`; `Settings/SettingsWindow.qml`, `Settings/RequestTab.qml` | Сохранить визуальный каркас, подменить привязки, расширить редактор типами и условиями |
| Окно | GladTranslate: `Main.qml`, `MainWindow/Header.qml`, `MainWindow/Footer.qml` | Сохранить оформление; вместо перевода добавить дерево, ленту и инспектор |
| Медиа | GladOCR: `MainWindow/ThumbDelegate.qml`, `MainWindow/ThumbPanel.qml`, `MainWindow/ImagePreview.qml` | Убрать OCR-зависимости, адаптировать ориентацию и подписи; видеоплеер собрать из тех же контролов |
| Подтверждение повтора | GladOCR: `Common/RerunConfirmDialog.qml` | Адаптировать текст и семантику кнопок к R04 |
| Хранение секретов | GladTranslate: `src/config/SecretStore.cpp`, `SecretStore.h`, `SecretStore_linux.cpp`, `SecretStore_mac.cpp`, `SecretStore_win.cpp` | Отдельно оценить после D2; заменить service ID и проверить недоступность хранилища |

## Правила переноса

1. Для каждого файла занести в ведомость: `upstream URL@SHA → исходный путь → целевой путь → лицензия → изменения → автор изменения`. Ведомость хранится в `THIRD_PARTY_NOTICES.md` или в `docs/DONORS.md` в зависимости от выбранной политики репозитория.
2. Сохранять copyright и лицензионные заголовки. Не удалять `LICENSE` и уведомления сторонних компонентов.
3. Менять `import GladTranslate`/`import GladOCR` на `import GladMediaGen`; зарегистрировать singleton до `qt_add_qml_module`; проверить `qrc`, переводы и ресурсы.
4. Не импортировать серверы, мастера установки моделей, обработчики OCR, обновление и прочие модули, не относящиеся к GladMediaGen.
5. Не смешивать две `Theme` и не добавлять произвольные цвета в новые компоненты. Отличия от донора должны быть объяснены в отчёте.
6. Обновлять закреплённый SHA донора только отдельным ревьюируемым изменением; после обновления повторить визуальную и лицензионную проверку.

## Приёмка

На одной ОС при одинаковом DPI показать две темы донора и приложения рядом. Сверить фон, рамку, шрифт, высоту и фокус кнопок, комбобокс, диалог, окно настроек. Проверить 100 %, 150 % и 200 % масштаба, клавиатурный фокус и `Accessible.name`. Каждое отличие объяснить. Снимки приложить к отчёту G03.

## Сверка G01 (2026-12-29)

Факты проверки локальных репозиториев доноров (**в G01 файлы не копировались; решение D2 принято владельцем 2026-12-29, перенос выполняется в `G03`/`G09`**):

- **`GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (обновлено с `14f13908b6967190f16b89f141b2fa88b1c2957d` по D2):** `HEAD` подтверждён, все 20 QML-файлов и 5 файлов `SecretStore*` из таблицы выше присутствуют, `LICENSE` — GNU GPL v3.0. За 4 коммита поверх `14f13908` изменены `SettingsWindow.qml`, `RequestTab.qml`, добавлен `RequestParamsPopup.qml` (доступен для рассмотрения в `G03`/`G09`); `Theme.qml`, `Common/*`, `Main.qml`, `Header.qml`, `Footer.qml`, `SecretStore*` не менялись.
- **`GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95` (обновлено с `89b03f952a4ed903b9536666fab88f29c5ca4c1b` по D2):** `HEAD` подтверждён, все 4 QML-файла из таблицы выше присутствуют, `LICENSE` — GNU GPL v3.0.
- **Лицензия UI-иконок:** файлы `resources/icons/ui/*.svg` в донорах содержат заголовок `<!-- @license lucide-static v0.553.0 - ISC -->`. При переносе обязательно внести в `THIRD_PARTY_NOTICES.md`.
- **Технические зависимости при переносе:**
  - `Theme.qml` требует C++ singleton `UiController` (`dark`, `language`); базовые токены `GladTranslate` и `GladOCR` совпадают (`overlay*` из `GladOCR` не нужны).
  - `Common/Icon.qml` использует `QtQuick.Effects` (`MultiEffect`) и SVG из `qrc:/icons/ui/<name>.svg` → требуются `Qt6::QuickEffects` (и `Qt6::ShaderTools`) + `Qt6::Svg`.
  - `GladOCR/Common/RerunConfirmDialog.qml` имеет 3 кнопки (`Only what's not done`, `Redo all`, `Cancel`) — потребуется адаптация к диалогу Да/Нет (по умолчанию Нет, `Esc = Нет`) для R04.
  - `GladTranslate/MainWindow/Header.qml` и `Footer.qml` привязаны к `Runtime`, `Settings`, `Controller` — переносить только визуальную структуру.
- **Дополнительные кандидаты из `GladTranslate` (вне текущей таблицы, на рассмотрение в `G03`/`G09`):** `WindowSettings.qml`, `Settings/SettingsSectionNav.qml`, `Settings/RequestParamsPopup.qml`, `Common/InterfaceSettings.qml`, `Settings/InterfaceSection.qml`, `Common/SegmentedControl.qml`, `Common/OptionCheck.qml`, `Common/SettingsTabBar.qml`.
- **Архитектурная заметка:** впоследствии общие элементы интерфейса планируется вынести в отдельный проект; при переносе сохранять минимальную связность `Common/` и `Theme.qml` с кодом `GladMediaGen`.
- **Выполнено в G03:** перенесены `Theme.qml`, 15 контролов `Common/`, `Settings/SettingsSectionNav.qml`, адаптирован `Common/RerunConfirmDialog.qml` (R04), перенесены 39 SVG-иконок (`lucide-static v0.553.0 - ISC`), `qtquickcontrols2.conf`, `UiController` и `WindowPlacement`. Ведомость заполнена в `THIRD_PARTY_NOTICES.md`.
- **Миграция на `GladUI` (`v0.1.0`, `59f63cc`):** `Theme.qml`, общие контролы (префикс `Glad*`), `SettingsSectionNav.qml`, `SliderNumberField.qml`, 44 UI SVG-иконки, `VisualDefaults`, `ModuleResources` и `WindowPlacement` вынесены в git submodule `extern/gladui` (`https://github.com/gladskikhda/GladUI`). Локальные дубликаты в `src/qml/`, `src/presentation/WindowPlacement.{h,cpp}` и `resources/icons/ui/` удалены. В `src/qml/Common/` остались только доменные компоненты `GladMediaGen` (`AspectRatioComboBox.qml`, `RerunConfirmDialog.qml`).
