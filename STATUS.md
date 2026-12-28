# GladMediaGen · состояние работ

**Правило:** этот файл изменяет только координатор. Исполнитель может предложить изменение статуса в отчёте. Статусы: `waiting`, `ready`, `active`, `review`, `blocked`, `merged`.

**Следующее действие:** `G04`, `G05`, `G06`, `G10` слиты в `main` — весь headless core готов (8/8 тестов). Следующая задача — **`G03` (`Визуальная основа`)**, которая закроет Рубеж B и откроет `G07`, `G08`, `G09`, `G11`.

| ID | Статус | Ветка / исполнитель | База SHA | PR / коммит | Проверки | Блокер / следующее действие |
|---|---|---|---|---|---|---|
| G01 | merged | `main` / координатор | `1de80fa` | `eecace4` | `python3 tools/validate_docs.py; git diff --check` | Закрыто владельцем (`D1–D6` приняты, `LICENSE` восстановлен, `Qt Multimedia` установлен); остаточный риск: без отдельного второго ревьюера (`AGENTS.md` §2) |
| G02 | merged | `g02-foundation` / агент | `29d4ebc` | `0eacb84` (`e035e99`) | `cmake; ctest (2/2); all_qmllint (0 warnings); validate_docs.py (0/0)` | Ворота A пройдены; сборка Qt 6.10.3 без сети, `FakeTransport`, порты домена готовы |
| G03 | ready | — | — | — | — | D2 принят; доноры: `GladTranslate@554764fe`, `GladOCR@d3c9d4fd` |
| G04 | merged | `g04-workspace` / агент | `3e19986` | `906e432` (`b5ab55c`) | `cmake; ctest (3/3); all_qmllint (0 warnings); validate_docs.py (0/0)` | Локальное хранилище, блокировка, миграция v0→v1, безопасная корзина готовы |
| G05 | merged | `g05-catalog` / агент | `f5fdd3d` | `29e85e6` (`828c35f`) | `cmake; ctest (5/5); all_qmllint (0 warnings); validate_docs.py (0/0)` | Декларативный каталог, валидация профилей v1, ревизии, `DeclarativeAdapter` готовы |
| G06 | merged | `g06-media` / агент | `e579f91` | `8133764` (`0f2d76e`) | `cmake; ctest (6/6); all_qmllint (0 warnings); validate_docs.py (0/0)` | Медиа-конвейер (`MediaInspector`, `AtomicMediaFile`, `ThumbnailPool`, `MediaStore`, `FileReveal`) готов |
| G07 | waiting | — | — | — | — | Ждёт G03, G04 |
| G08 | waiting | — | — | — | — | Ждёт G03, G04, G06 |
| G09 | waiting | — | — | — | — | Ждёт G03, G05 (D2 принят для `SecretStore`) |
| G10 | merged | `g10-jobs` / агент | `8d2dbb3` | `4890903` (`207a6e6`) | `cmake; ctest (8/8); all_qmllint (0 warnings); validate_docs.py (0/0)` | Автомат генерации, восстановление, `partial`/`retryDownload`, `MockTransport` готовы |
| G11 | waiting | — | — | — | — | Ждёт G03, G04, G06 (`Qt Multimedia` установлен) |
| G12 | waiting | — | — | — | — | Ждёт G07–G11 (D6 закрыт) |
| G13 | waiting | — | — | — | — | Ждёт G12; контракт KodikRouter и ручные платные тесты владельцем по D3 |
| G14 | waiting | — | — | — | — | Ждёт G13; верификация матрицы, ручные платные тесты владельцем по D3 |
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
