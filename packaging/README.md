# Упаковка GladMediaGen (целевые ОС по D1: macOS, Windows 11, Linux)

Все установочные пакеты собираются в режиме `Release` с `Qt 6.10.3` и включают необходимые QML-модули, плагины `Qt Multimedia`, файл `LICENSE` и уведомления `THIRD_PARTY_NOTICES.md`. Пользователю **не требуется** установленный Qt SDK.

## macOS

```bash
packaging/macos/package-macos.sh --qt-prefix ~/Qt/6.10.3/macos
```

Результат:
- `dist/macos/GladMediaGen.app` (переносимый бандл);
- `dist/macos/GladMediaGen-0.1.0-macos-arm64.dmg` (образ с ярлыком `/Applications`).

Скрипт проверяет наличие плагинов `Qt Multimedia`, переносит внешние dylib, проверяет отсутствие утечек путей `/opt/homebrew` / `$HOME/Qt` через `otool -L` и проверяет подпись (`codesign --verify --deep --strict`). Для распространения за пределами локальной машины укажите Developer ID через `--sign` и выполните notarization.

## Windows 11

В консоли разработчика MSVC x64:

```powershell
pwsh packaging/windows/package-windows.ps1 -QtPrefix "C:\Qt\6.10.3\msvc2022_64"
```

Результат: `dist/windows/GladMediaGen-0.1.0-windows-x64.zip` (самодостаточный каталог, подготовленный через `windeployqt --release --qmldir src/qml`).

## Linux (Ubuntu 24.04+)

```bash
packaging/linux/package-linux.sh --qt-prefix ~/Qt/6.10.3/gcc_64
```

Результат: `dist/linux/GladMediaGen-0.1.0-linux-<arch>.tar.gz` с `gladmediagen.sh`, `qt.conf`, плагинами `platforms`/`multimedia`/`imageformats`/`tls`, `.desktop`-файлом, `LICENSE` и `THIRD_PARTY_NOTICES.md`.

## Проверка чистой установки, удаления и сохранности проектов

На каждой целевой ОС (D1) проверьте:
1. Запуск без `QT_PLUGIN_PATH` / Qt SDK (например, `--smoke-exit` и `--demo --data-dir <temp>`).
2. Создание тестового проекта с кириллицей и пробелами, генерация/открытие результата, закрытие.
3. Удаление установленного пакета (корзина/деинсталляция): папка проекта и `AppDataLocation` пользователя **не удаляются**.
4. Установка новой версии (или откат на предыдущую): ранее созданные проекты открываются без сети.
5. Воспроизведение MP4 во встроенном плеере `Qt Multimedia` или через кнопку «Открыть внешне».
