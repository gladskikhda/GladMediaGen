# Матрица провайдеров и моделей

Стартовое состояние — **не проверено**. Матрица не является обещанием поддержки. Заполняет G14 по фактическим доказательствам; до этого профили в `examples/` синтетические и выключены. Для каждой строки нужны источник, дата проверки, режимы, ограничения, формат результата и статус. Live-проверка разрешена только при D3.

| Провайдер | Модель | Публичный адрес | Что известно на старте | Статус | Доказательство / задача |
|---|---|---|---|---|---|
| RouterAI | alibaba/happywan | https://routerai.ru/models/alibaba/happywan#api | Публичный пример: асинхронный ответ `id`/`polling_url`, `frame_images`, `input_references`; live не запускался | не проверено | G14 |
| RouterAI | bytedance/seedance-2.6-flash | https://routerai.ru/models/bytedance/seedance-2.6-flash#api | Публичный пример: `POST`, `GET /v1/videos/{id}`, `/content`; live не запускался | не проверено | G14 |
| RouterAI | bytedance-seed/seedream-5-5 | https://routerai.ru/models/bytedance-seed/seedream-5-5#api | Публичный пример: `data[].b64_json`, `input_references`; live не запускался | не проверено | G14 |
| RouterAI | google/gemini-nano-banana-3 | https://routerai.ru/models/google/gemini-nano-banana-3#api | Публичный пример: варианты `images` и `chat/completions`; live не запускался | не проверено | G14 |
| KodikRouter | alibaba/happywan | https://kodikrouter.ru/models/alibaba%2Fhappywan | Страница не подтверждена; контракт не считать равным RouterAI | не проверено | G14 |
| KodikRouter | bytedance/seedance-2.6 | https://kodikrouter.ru/models/bytedance%2Fseedance-2.6 | Страница не подтверждена; не путать с `seedance-2.6-flash` RouterAI | не проверено | G14 |
| KodikRouter | bytedance-seed/seedream-5-5 | https://kodikrouter.ru/models/bytedance-seed%2Fseedream-5-5 | Страница не подтверждена | не проверено | G14 |
| KodikRouter | google/gemini-nano-banana-3 | https://kodikrouter.ru/models/google%2Fgemini-nano-banana-3 | Страница не подтверждена | не проверено | G14 |

## Что добавить в строку после проверки

- точный `base URL`, метод и путь, схему авторизации;
- дату и ссылку на документацию;
- поддерживаемые режимы и поля с единицами и ограничениями;
- типы и лимиты вложений;
- формат результата, срок жизни ссылки, статусы и ошибки;
- результат contract-теста и, при D3, обезличенный результат контрольного запуска;
- решение: `enabled: true`, `enabled: false`, `требуется адаптер`, `не поддерживается`.

Не вносите ключи, токены, подписанные URL и пользовательские медиа. Не копируйте настройки одного провайдера другому только по совпадению названия модели.
