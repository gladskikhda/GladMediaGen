# GladMediaGen · состояние работ

**Правило:** этот файл изменяет только координатор. Исполнитель может предложить изменение статуса в отчёте. Статусы: `waiting`, `ready`, `active`, `review`, `blocked`, `merged`.

**Следующее действие:** **`G13` (KodikRouter: sync image `seedream-5-5` и async video `seedance-2.6`) полностью подтверждён владельцем по D3 и переведён в `merged` (`ca99048`).** Задача **`G14` (Матрица провайдеров — все 8 пар)** переведена в **`ready`**.

| ID | Статус | Ветка / исполнитель | База SHA | PR / коммит | Проверки | Блокер / следующее действие |
|---|---|---|---|---|---|---|
| G01 | merged | `main` / координатор | `1de80fa` | `eecace4` | `python3 tools/validate_docs.py; git diff --check` | Закрыто владельцем (`D1–D6` приняты, `LICENSE` восстановлен, `Qt Multimedia` установлен); остаточный риск: без отдельного второго ревьюера (`AGENTS.md` §2) |
| G02 | merged | `g02-foundation` / агент | `29d4ebc` | `0eacb84` (`e035e99`) | `cmake; ctest (2/2); all_qmllint (0 warnings); validate_docs.py (0/0)` | Ворота A пройдены; сборка Qt 6.10.3 без сети, `FakeTransport`, порты домена готовы |
| G03 | merged | `g03-ui-base` / агент | `1d014e1` | `d1cf446` (`9e86b26`) | `cmake; ctest (9/9); all_qmllint (0 warnings); validate_docs.py (0/0)` | Тема и контролы Glad, 39 иконок, `UiController`, `WindowPlacement`, 3-панельный каркас; ручная визуальная сверка в 2 темах/3 масштабах рекомендуется владельцу |
| G04 | merged | `g04-workspace` / агент | `3e19986` | `906e432` (`b5ab55c`) | `cmake; ctest (3/3); all_qmllint (0 warnings); validate_docs.py (0/0)` | Локальное хранилище, блокировка, миграция v0→v1, безопасная корзина готовы |
| G05 | merged | `g05-catalog` / агент | `f5fdd3d` | `29e85e6` (`828c35f`) | `cmake; ctest (5/5); all_qmllint (0 warnings); validate_docs.py (0/0)` | Декларативный каталог, валидация профилей v1, ревизии, `DeclarativeAdapter` готовы |
| G06 | merged | `g06-media` / агент | `e579f91` | `8133764` (`0f2d76e`) | `cmake; ctest (6/6); all_qmllint (0 warnings); validate_docs.py (0/0)` | Медиа-конвейер (`MediaInspector`, `AtomicMediaFile`, `ThumbnailPool`, `MediaStore`, `FileReveal`) готов |
| G07 | merged | `g07-workspace-ui` / агент | `082cd30` | `0022fb7` (`09ed430`) | `cmake; ctest (10/10); all_qmllint (0 warnings); validate_docs.py (0/0)` | Дерево проектов/чатов, drag-and-drop в группе, закрепления, удаление с проверками, read-only, восстановление выбора |
| G08 | merged | `g08-composer` / агент | `64e1208` | `e2480c9` (`4fdb276`) | `cmake; ctest (12/12); all_qmllint (0 warnings); validate_docs.py (0/0)` | Черновик с автосохранением и конфликтом ревизий, карусели вложений, `@`-теги, роли кадров, async-импорт, безопасный повтор R04 |
| G09 | merged | `g09-settings` / агент | `709e4fb` | `30a856f` (`36cbdb7`) | `cmake; ctest (14/14); all_qmllint (0 warnings); validate_docs.py (0/0)` | Перенесён `SecretStore*` (D2), окно настроек (4 раздела), динамический инспектор, офлайн-предпросмотр с маскированием ключей, импорт/экспорт |
| G10 | merged | `g10-jobs` / агент | `8d2dbb3` | `4890903` (`207a6e6`) | `cmake; ctest (8/8); all_qmllint (0 warnings); validate_docs.py (0/0)` | Автомат генерации, восстановление, `partial`/`retryDownload`, `MockTransport` готовы |
| G11 | merged | `g11-history` / агент | `56e0a68` | `a0d7e00` (`a886107`) | `cmake; ctest (15/15); all_qmllint (0 warnings); validate_docs.py (0/0)` | Постраничная лента (100 записей), снимок параметров, просмотрщик изображений (`GladOCR`), ленивый `QtMultimedia`-плеер без автовоспроизведения, экспорт/восстановление по SHA-256 |
| G12 | merged | `g12-offline-slice` / агент | `deb24bd` | `6bf78f7` (`6f3991b`) | `cmake; ctest (17/17); all_qmllint (0 warnings); validate_docs.py (0/0)` | Сквозная офлайн-студия (`OfflineStudioController`, `MockTransport`, бейдж ДЕМО, диалог закрытия R11), тесты Демо 1–3; ждёт ручного прогона Демо 1 |
| G13 | merged | `g13-kodikrouter-slice` / агент | `f4bef4e` | `975e3af` (`ea880eb`) | `cmake; ctest (19/19); all_qmllint (0 warnings); validate_docs.py (0/0); jsonschema (2/2); D3 live (seedream-5-5 + seedance-2.6)` | Закрыто владельцем: оба маршрута KodikRouter (sync image `text` и async video `text`) успешно сгенерированы, проверены и воспроизведены локально |
| G14 | ready | — | — | — | — | G13 merged; следующий шаг — полная матрица 8 пар, выключенные профили и офлайн contract-тесты |
| G15 | waiting | — | — | — | — | Ждёт G14; целевые ОС Windows 11, Linux, macOS (D1) |

## Журнал решений и блокеров

Записи о принятых решениях ведутся в [`docs/DECISIONS.md`](docs/DECISIONS.md). Здесь фиксируются только изменения статуса и ссылки на отчёты; не дублируйте сюда переписку.

| Когда | Задача | Событие | Ссылка |
|---|---|---|---|
| — | — | Начальное состояние комплекта 1.1 | `README.md`, `PLAN.md` |
| 2026-12-29 | G01 | Выполнена сверка требований, доноров, окружения и трассировки; переведено в `review` | `docs/G01-REVIEW.md`, `docs/DECISIONS.md` |
| 2026-12-29 | G01 | Владелец принял `D1–D6`, восстановил `LICENSE` и установил `Qt Multimedia`; `G01` → `merged`, `G02` → `ready` | `docs/DECISIONS.md`, `docs/G01-REVIEW.md` |
| 2026-12-29 | chore | Установлен `jsonschema` (`validate_docs.py`: 0 ошибок / 0 предупреждений); добавлены `.github/PULL_REQUEST_TEMPLATE.md` и `.github/workflows/ci.yml` | `29d4ebc` (`284f3d0`) |
| 2026-12-29 | G02 | Каркас CMake/C++20/Qt 6.10.3, DTO и 7 портов домена, `FakeClock`/`FakeTransport`/`TempDirGuard`, `test_foundation` + `test_app_smoke`, `all_qmllint`; `G02` → `merged`, `G03–G06` → `ready` | `0eacb84` (`e035e99`) |
| 2026-12-29 | G04 | Доменные правила `WorkspaceOrdering`/`PathSafety`, `gladmediagen_storage` (`WorkspaceStore`, `ChatStore`, `ProjectLock`, `AtomicJson`, `StorageMigration`, `SystemTrashBackend`), фикстуры v0 и `test_storage` с межпроцессным lock-хелпером; `G04` → `merged` | `906e432` (`b5ab55c`) |
| 2026-12-29 | G05 | `gladmediagen_catalog` (`ProfileValidator`, `ModelCatalog`, `DeclarativeAdapter`), `test_catalog` + `test_catalog_contracts`; `G05` → `merged` | `29e85e6` (`828c35f`) |
| 2026-12-29 | G06 | `gladmediagen_media` (`MediaInspector`, `AtomicMediaFile`, `ThumbnailPool`, `FileReveal`, `MediaStore`), синтетические фикстуры и `test_media`; `G06` → `merged`, `G10` → `ready` | `8133764` (`0f2d76e`) |
| 2026-12-29 | G10 | `gladmediagen_jobs` (`GenerationEngine`, `DiagnosticLog`, `MockTransport`), `test_job_state_machine` + `test_job_engine`; `G10` → `merged` | `4890903` (`207a6e6`) |
| 2026-12-29 | G03 | Перенесены `Theme.qml`, 15 контролов `Common/`, `SettingsSectionNav.qml`, `RerunConfirmDialog.qml` (R04), 39 иконок `lucide-static v0.553.0 - ISC`, `UiController`, `WindowPlacement`, 3-панельный каркас, `test_visual_base`; `G03` → `merged`, `G07/G08/G09/G11` → `ready` | `d1cf446` (`9e86b26`) |
| 2026-12-29 | G03 | По итогам ручной проверки убраны лишние рамки в `Main.qml`, `IconToolButton.qml`, `LLOButton.qml` (единая карточка композера, `cardRadius: 10`), подтверждено владельцем | `082cd30` (`36d28ee`) |
| 2026-12-29 | G07 | `WorkspaceTreeModel`, `WorkspaceViewModel`, `src/qml/Workspace/*` (диалоги создания, переименования, безопасной корзины R10), интеграция в `main.cpp`/`Main.qml`, `test_workspace_ui`; `G07` → `merged` | `0022fb7` (`09ed430`) |
| 2026-12-29 | G08 | `PromptTagParser`, `ComposerViewModel`, `src/qml/Composer/{AttachmentCard,ComposerPanel}.qml`, интеграция в `main.cpp`/`Main.qml`, `test_prompt_tag_parser` + `test_composer_ui`; `G08` → `merged` | `e2480c9` (`4fdb276`) |
| 2026-12-29 | G09 | Перенесён `SecretStore*` (`GladTranslate@554764fe`, `THIRD_PARTY_NOTICES.md`), `CatalogViewModel`, `InspectorViewModel`, `InspectorPanel`, `SettingsWindow` (4 раздела), `test_secret_store` + `test_settings_inspector`; `G09` → `merged` | `30a856f` (`36cbdb7`) |
| 2026-12-29 | G11 | `HistoryListModel`, `HistoryViewModel`, `src/qml/History/*` (просмотрщик на базе `GladOCR`, ленивый `QtMultimedia`-плеер, `THIRD_PARTY_NOTICES.md`), `test_history_ui`; `G11` → `merged`, `G12` → `ready` | `a0d7e00` (`a886107`) |
| 2026-12-29 | G12 | `OfflineStudioController`, `--demo`, диалог закрытия с активными задачами R11, `test_offline_e2e` (Демо 1) + `test_offline_resilience` (Демо 2–3); `G12` → `merged`, `G13` → `ready` | `6bf78f7` (`6f3991b`) |
| 2026-12-29 | G13 | Реализован `HttpTransport` (строгий TLS, ручные редиректы без утечки ключа, `abortLocal`, таймауты, лимит размера), добавлены выключенные профили `profiles/kodikrouter/{seedream-5-5,seedance-2.6}.json`, обновлена `docs/PROVIDER_MATRIX.md`, добавлены `test_http_transport` и `test_kodikrouter_contracts`; `G13` → `review` (ждёт ручной live-проверки владельцем по D3) | `975e3af` (`ea880eb`) |
| 2026-12-29 | G13 | Владелец подтвердил в ручном D3-прогоне sync image `bytedance-seed/seedream-5-5` (101 КБ JPEG) и async video `bytedance/seedance-2.6` (6.7 МБ MP4, `0:04`, `720p`; `HTTP 400` на `480p` → допустимы `720p, 1080p, 4K`); исправлены `LLOSpinBox`, вывод санитизированных HTTP-ошибок, авто-инкремент ревизии при импорте и удаление выключенного профиля; `G13` → `merged`, `G14` → `ready` | `b7a6d5a`, `ca99048` |
