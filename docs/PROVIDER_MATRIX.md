# Матрица провайдеров и моделей

Стартовое состояние — **не проверено**. Матрица не является обещанием поддержки. Заполняет G14 по фактическим доказательствам; до этого профили в `examples/` синтетические и выключены. Для каждой строки нужны источник, дата проверки, режимы, ограничения, формат результата и статус. Live-проверка разрешена только при D3.

| Провайдер | Модель | Публичный адрес | Что известно на старте | Статус | Доказательство / задача |
|---|---|---|---|---|---|
| RouterAI | alibaba/happywan | https://routerai.ru/models/alibaba/happywan#api | Публичный пример: асинхронный ответ `id`/`polling_url`, `frame_images`, `input_references`; live не запускался | не проверено | G14 |
| RouterAI | bytedance/seedance-2.6-flash | https://routerai.ru/models/bytedance/seedance-2.6-flash#api | Публичный пример: `POST`, `GET /v1/videos/{id}`, `/content`; live не запускался | не проверено | G14 |
| RouterAI | bytedance-seed/seedream-5-5 | https://routerai.ru/models/bytedance-seed/seedream-5-5#api | Публичный пример: `data[].b64_json`, `input_references`; live не запускался | не проверено | G14 |
| RouterAI | google/gemini-nano-banana-3 | https://routerai.ru/models/google/gemini-nano-banana-3#api | Публичный пример: варианты `images` и `chat/completions`; live не запускался | не проверено | G14 |
| KodikRouter | alibaba/happywan | https://kodikrouter.ru/models/alibaba%2Fhappywan | Страница не подтверждена; контракт не считать равным RouterAI | не проверено | G14 |
| KodikRouter | bytedance/seedance-2.6 | https://kodikrouter.ru/models/bytedance%2Fseedance-2.6 | `POST https://api.kodikrouter.ru/v1/videos` → `GET /v1/videos/{id}` → `GET /v1/videos/{id}/content` (`Bearer`), `aspect_ratio=16:9`, `duration=4`, `resolution=720p`; MP4 (`6.7 МБ`, `0:04`) проверен и воспроизведён локально; API вернул `HTTP 400` на `480p` (`Supported resolutions: 720p, 1080p, 4K`) (`2026-12-29`, режим `text`; `reference`/`frames` — только офлайн-фикстуры) | подтверждено (D3 live: text; contract-тесты офлайн) | G13 (`test_kodikrouter_contracts`, ручной прогон владельца D3 2026-12-29) |
| KodikRouter | bytedance-seed/seedream-5-5 | https://kodikrouter.ru/models/bytedance-seed%2Fseedream-5-5 | `POST https://api.kodikrouter.ru/v1/images/generations` (`Bearer`), `aspect_ratio`, `resolution`, `output_format`, `n`, `response_format: "b64_json"`, ответ `data[].b64_json` проверен по сигнатуре JPEG и сохранён локально (`2026-12-29`, режим `text`; `reference` — только офлайн-фикстуры) | подтверждено (D3 live: text; contract-тесты офлайн) | G13 (`test_kodikrouter_contracts`, ручной прогон владельца D3 2026-12-29) |
| KodikRouter | google/gemini-nano-banana-3 | https://kodikrouter.ru/models/google%2Fgemini-nano-banana-3 | Страница не подтверждена | не проверено | G14 |

## Контракт первого облачного среза · KodikRouter (G13, 2026-12-29)

- **Источник документации:** https://kodikrouter.ru/docs (сверено по публичным выдержкам 2026-12-29; карточки конкретных моделей на `kodikrouter.ru/models/...` рендерятся SPA и требуют ручной сверки владельцем при D3).
- **Base URL:** `https://api.kodikrouter.ru` (только HTTPS; проверка сертификата обязательна).
- **Авторизация:** `Authorization: Bearer <token>` (хранится только в системном `SecretStore`, привязана к точному origin `https://api.kodikrouter.ru`, сбрасывается при смене origin и не отправляется при редиректах / на CDN).
- **Состояние профилей:** оба профиля в `profiles/kodikrouter/` поставляются с `enabled: false` до ручного live-подтверждения владельцем (решение D3).

| Профиль | Эндпоинты и метод | Режимы / поля / лимиты (черновик) | Формат результата | Маппинг ошибок | Решение |
|---|---|---|---|---|---|
| `profiles/kodikrouter/seedream-5-5.json` (`bytedance-seed/seedream-5-5`, sync) | `POST /v1/images/generations` | `text`, `reference` (до 4 `image`, 10 МБ/файл); `aspect_ratio` (`1:1`, `16:9`, `9:16`, `4:3`, `3:4`), `resolution` (`1K`, `2K`, `4K`), `output_format` (`png`, `jpeg`, `webp`), `n` (`1..4`), `response_format: "b64_json"` | `base64` (`data[].b64_json`), проверка сигнатуры/MIME до записи | `401/403` → `Credentials`, `400/422` → `ValidationFailed`, `429` → `RateLimit` (без автоповтора POST), таймаут/5xx/редирект → `Unknown`, неверный MIME → `InvalidMedia` | подтверждён для включения пользователем (`text`, D3 live 2026-12-29: `aspect_ratio=16:9`, `resolution=1K`, `output_format=jpeg`, `n=1`, 101 КБ); в файле репозитория оставлен `enabled: false` (политика импорта); `reference` — ждёт отдельного прогона |
| `profiles/kodikrouter/seedance-2.6.json` (`bytedance/seedance-2.6`, async) | `POST /v1/videos`, `GET /v1/videos/{id}`, `GET /v1/videos/{id}/content` | `text`, `reference` (до 4 `image`, 10 МБ/файл), `frames` (`first_frame` 1, `last_frame` 0..1); `aspect_ratio` (`16:9`, `9:16`, `1:1`), `duration` (`4..10` с), `resolution` (`720p`, `1080p`, `4K`) | `binary` (`video/mp4`), статусы pending: `queued`/`pending`/`processing`/`in_progress`, ready: `completed`/`succeeded`, failed: `failed`/`cancelled`/`expired` | `401/403` → `Credentials`, `400/422` → `ValidationFailed`, `429` → `RateLimit` + `Retry-After` на GET (пауза после 5 ошибок), `404/410` → `Expired`, таймаут POST → `Unknown`, неверный MIME → `InvalidMedia` | подтверждён для включения пользователем (`text`, D3 live 2026-12-29: `aspect_ratio=16:9`, `duration=4`, `resolution=720p`, MP4 6.7 МБ, `0:04`; `HTTP 400` на `480p` → допустимы `720p, 1080p, 4K`); в файле репозитория оставлен `enabled: false` (политика импорта); `reference`/`frames` — ждёт отдельного прогона |

> **Примечание:** настройки RouterAI вслепую не переносились. Параметры, допустимые роли вложений, точные статусы и срок жизни результата должны быть подтверждены владельцем в ручном прогоне D3 (контроль бюджета на стороне владельца) перед установкой `enabled: true`. Никакие ключи, промпты, локальные пути, base64 и подписанные URL не попадают в логи и эту матрицу.

## Что добавить в строку после проверки

- точный `base URL`, метод и путь, схему авторизации;
- дату и ссылку на документацию;
- поддерживаемые режимы и поля с единицами и ограничениями;
- типы и лимиты вложений;
- формат результата, срок жизни ссылки, статусы и ошибки;
- результат contract-теста и, при D3, обезличенный результат контрольного запуска;
- решение: `enabled: true`, `enabled: false`, `требуется адаптер`, `не поддерживается`.

Не вносите ключи, токены, подписанные URL и пользовательские медиа. Не копируйте настройки одного провайдера другому только по совпадению названия модели.
