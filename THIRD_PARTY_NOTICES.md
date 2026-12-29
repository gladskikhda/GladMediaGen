# Сторонние компоненты и лицензии

Ниже зафиксировано происхождение перенесённых компонентов по решению **D2** (2026-12-29). Копирование выполнено с закреплённых `HEAD` репозиториев линейки Glad.

| Компонент / файл | Источник (URL@SHA) | Лицензия | Что изменено | Уведомление |
|---|---|---|---|---|
| `src/qml/Theme.qml` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/qml/Theme.qml`) | GNU GPL v3.0 | Замена `import GladTranslate` → `import GladMediaGen` | `LICENSE` |
| `src/qml/Common/{LLOButton,LLOLabel,LLOComboBox,LLOSpinBox,LLOCheckBox,LLORadioButton,Icon,IconToolButton,DialogButtons,SettingsSurface,SettingsFooter,SecretKeyField,ParamsTableEditor,SegmentedControl,SettingsTabBar}.qml` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/qml/Common/*.qml`) | GNU GPL v3.0 | Замена `import GladTranslate` → `import GladMediaGen` | `LICENSE` |
| `src/qml/Settings/SettingsSectionNav.qml` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/qml/Settings/SettingsSectionNav.qml`) | GNU GPL v3.0 | Замена `import GladTranslate` → `import GladMediaGen` | `LICENSE` |
| `src/presentation/UiController.{h,cpp}` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/app/UiController.{h,cpp}`) | GNU GPL v3.0 | Namespace `gladmediagen::presentation`, хранение темы и геометрии панелей через `QSettings` без секретов | `LICENSE` |
| `src/presentation/WindowPlacement.{h,cpp}` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/app/WindowPlacement.{h,cpp}`) | GNU GPL v3.0 | Namespace `gladmediagen::presentation` | `LICENSE` |
| `resources/qtquickcontrols2.conf`, `resources/resources.qrc` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`resources/*`) | GNU GPL v3.0 | Без изменений | `LICENSE` |
| `resources/icons/ui/*.svg` (39 файлов) | `lucide-static v0.553.0` (через `GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e/resources/icons/ui/*.svg`) | ISC | Без изменений; заголовки `@license lucide-static v0.553.0 - ISC` сохранены в каждом SVG | В заголовке каждого файла |
| `src/qml/Common/RerunConfirmDialog.qml` | `https://github.com/gladskikhda/GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95` (`src/qml/Common/RerunConfirmDialog.qml`) | GNU GPL v3.0 | Адаптировано к R04: Да / Нет, по умолчанию Нет, `Esc = Нет`, стилизация через `Theme` | `LICENSE` |
| `src/config/SecretStore.{h,cpp}`, `SecretStore_{mac,win,linux}.cpp` | `https://github.com/gladskikhda/GladTranslate@554764fee59463bf70e86decc3e4685e2943bb5e` (`src/config/SecretStore*`) | GNU GPL v3.0 | Namespace `gladmediagen::config`, service ID `org.gladmediagen.app` / `GladMediaGen:`, добавлен `IBackend` для тестов и флаг `isSessionOnly` | `LICENSE` |
| `src/qml/History/ImageViewerDialog.qml` | `https://github.com/gladskikhda/GladOCR@d3c9d4fdba4748b512d29a958222168f8eacbb95` (`src/qml/MainWindow/ImagePreview.qml`) | GNU GPL v3.0 | Удалены OCR-оверлеи; логика масштабирования/панорамирования (`zoom`, `panX/Y`, `clampPan`) адаптирована в модальный просмотрщик результата | `LICENSE` |

| Qt 6.10.3 Runtime (Core, Gui, Widgets, Network, Concurrent, Qml, Quick, QuickControls2, QuickDialogs2, QuickEffects, ShaderTools, Svg, DBus on Linux) | `https://www.qt.io` (поставляется в бандле через `macdeployqt` / `windeployqt` / системные библиотеки Linux) | GNU LGPL v3.0 / GPL v3.0 | Динамическая линковка без модификаций (совместимо с GNU GPL v3.0 проекта) | `LICENSE` / уведомления Qt в бандле |
| Qt Multimedia 6.10.3 и системный медиа-бэкенд (AVFoundation / WMF / FFmpeg) | `https://www.qt.io`, `https://ffmpeg.org` (при использовании FFmpeg backend) | GNU LGPL v3.0 / LGPL v2.1+ | Динамическая линковка; воспроизведение запускается только по явному действию пользователя | `LICENSE` / уведомления Qt в бандле |

Правила: сохранять copyright и лицензионные заголовки; не удалять `LICENSE` и уведомления; обновлять таблицу при каждом переносе.
