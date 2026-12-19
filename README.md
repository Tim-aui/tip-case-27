# StockKeeper — система управления складом

[![Тесты](https://github.com/Tim-aui/tip-case-27/actions/workflows/ci.yml/badge.svg)](https://github.com/Tim-aui/tip-case-27/actions/workflows/ci.yml)

Проект по дисциплине «Технологии индустриального программирования», тема № 27
«Система управления складом (Inventory Management)».
Авторы: Баринин Т. М., Ермаков А. В., Блох М. Е. (ЭФБО-04-25).

## Суть проекта

StockKeeper — кроссплатформенное консольное приложение на C++17 для учёта товаров
на складе малого предприятия. Оно заменяет учёт в Excel:

- справочники товаров, категорий и поставщиков;
- приходные и расходные накладные. Остатки меняются только проведением документа,
  атомарно. Расход сверх остатка невозможен;
- сторнирование вместо редактирования проведённых документов, полная история движений;
- инвентаризация: опись в CSV, загрузка фактических количеств, ведомость расхождений;
- контроль минимальных остатков и автоматические черновики заказов поставщикам,
  выгрузка заказа в CSV для Excel;
- отчёты: остатки на дату, движение за период, ABC-анализ;
- импорт и экспорт CSV (UTF-8 / Windows-1251, разделители `;` и `,`);
- пользователи с ролями (кладовщик, менеджер, администратор), блокировка после
  5 неверных паролей, журнал аудита, резервное копирование и восстановление.

Требования и UML-диаграммы — в [docs/SRS_StockKeeper.pdf](docs/SRS_StockKeeper.pdf).
Диаграмма классов фактической реализации — [docs/uml/class_impl.svg](docs/uml/class_impl.svg).

## Структура репозитория

```
├── CMakeLists.txt          корневой файл сборки
├── Dockerfile              образ программы
├── .github/workflows/      CI: тесты при push, дистрибутивы по меткам
├── cmake/                  пользовательские модули CMake
│   ├── CompilerWarnings.cmake
│   ├── Packaging.cmake     установка и дистрибутивы (CPack)
│   └── PreventInSourceBuilds.cmake
├── include/stockkeeper/    публичные заголовки (.h)
├── src/                    исходный код (.cpp) и main.cpp
├── tests/                  модульные тесты GoogleTest и сквозной сценарий e2e.sh
├── examples/               демонстрационные CSV-файлы
└── docs/                   SRS (pdf/html) и UML (PlantUML + SVG)
```

### Модули

| Модуль (`.h` + `.cpp`) | Назначение |
|---|---|
| `money` | денежные суммы в целых копейках (без ошибок округления) |
| `util` | даты, строки, UTF-8 (регистр кириллицы), CP1251 → UTF-8 |
| `crypto` | собственные SHA-256, HMAC-SHA256, PBKDF2 для хранения паролей |
| `user` | пользователь, роли, матрица прав доступа |
| `product` | товар, категория, поставщик, позиция остатка |
| `document` | абстрактный `Document` и наследники: `GoodsReceipt`, `GoodsIssue`, `InventoryCount`, `PurchaseOrder` |
| `csv` | чтение и запись CSV |
| `table` | табличный вывод в консоль и в CSV |
| `repository.h` | интерфейс `IRepository<T>` |
| `sqlite_storage` | подключение к SQLite, схема, транзакции, резервные копии |
| `repositories` | реализации `IRepository<T>` и хранилище документов |
| `audit_log` | журнал аудита (неизменяемый) |
| `auth_service` | вход, сессии, блокировка, управление пользователями |
| `stock_service` | проведение документов, сторно, остатки, история, инвариант |
| `order_service` | минимальные остатки и заказы поставщикам |
| `report_service` | отчёты |
| `csv_importer` | импорт справочников, остатков, строк документов, описи |
| `application` | корень композиции: создаёт и связывает все сервисы |
| `args`, `console` | разбор аргументов, ввод пароля без эха |
| `cli_controller` | команды, справка, интерактивный режим |

## Зависимости

| Что | Зачем | Установка |
|---|---|---|
| CMake ≥ 3.16 | сборка | `brew install cmake` / `sudo apt install cmake` |
| Компилятор C++17 (GCC ≥ 9, Clang ≥ 10, MSVC 2019) | компиляция | Xcode CLT / `sudo apt install g++` |
| **SQLite 3** (библиотека и заголовки) | хранение данных | macOS — входит в систему; `sudo apt install libsqlite3-dev`; Windows — `vcpkg install sqlite3` |
| GoogleTest (необязательно) | модульные тесты | загружается автоматически при `-DSTOCKKEEPER_BUILD_TESTS=ON` |

Сторонние библиотеки: **SQLite 3** (хранение) и, только для тестов, **GoogleTest**.
Учётная логика, разбор CSV и аргументов, хеширование паролей (SHA-256/PBKDF2)
реализованы в проекте самостоятельно.

## Сборка

Сборка выполняется только в отдельной директории (out-of-source):

```bash
cmake -S . -B build
cmake --build build
cd build
./stockkeeper
```

Без аргументов программа выводит список команд. Справка по команде:
`./stockkeeper help issue` или `./stockkeeper issue --help`.

Сборка и запуск тестов:

```bash
cmake -S . -B build-tests -DSTOCKKEEPER_BUILD_TESTS=ON
cmake --build build-tests
cd build-tests && ctest --output-on-failure
```

## Docker

```bash
docker build -t stockkeeper .
docker run --rm -it -v stockkeeper-data:/data stockkeeper init
docker run --rm -it -v stockkeeper-data:/data stockkeeper login admin
docker run --rm -it -v stockkeeper-data:/data stockkeeper shell
```

База, сессия и резервные копии хранятся в томе `stockkeeper-data` и сохраняются
после удаления контейнера. Программа работает от непривилегированного пользователя.

## CI и дистрибутивы

**При каждом push** (`.github/workflows/ci.yml`) тесты выполняются на Linux (GCC, Clang),
macOS и Windows, отдельно — под AddressSanitizer и UBSan. Покрытие бизнес-логики должно
быть не ниже 70 % (NFR-11). Образ Docker собирается и проходит сквозной сценарий.

**При присвоении метки** (`.github/workflows/release.yml`) те же тесты запускаются снова,
затем собираются дистрибутивы: `.tar.gz` и `.deb` для Linux (x86_64, arm64), `.tar.gz`
для macOS, `.zip` для Windows и образ в `ghcr.io`. Каждый архив перед публикацией
распаковывается и проходит сквозной сценарий. Файлы появляются в разделе Releases.

```bash
git tag v1.0.0            # должна совпадать с VERSION в CMakeLists.txt
git push origin v1.0.0
```

Что проверяют тесты: отказ при нехватке товара и откат документа целиком, одновременное
списание с нескольких рабочих мест, матрицу прав на уровне команд, восстановление из копии,
автозаказ, сторно, инвентаризацию через выгруженный файл, импорт «всё или ничего».

## Пример запуска

Все команды выполняются из каталога `build`, куда при сборке копируется `examples/`.
База создаётся в файле `stockkeeper.db` текущего каталога; другой путь задаётся
`--db ФАЙЛ` или переменной `STOCKKEEPER_DB`. Пароль вводится с клавиатуры без
отображения. В скриптах его можно передать через стандартный ввод (`echo пароль | ...`).

```text
$ ./stockkeeper init                      # создать базу и администратора admin
$ ./stockkeeper login admin
$ ./stockkeeper user add manager1 --role manager
$ ./stockkeeper user add storekeeper1 --role storekeeper

$ ./stockkeeper login manager1
$ ./stockkeeper import suppliers examples/suppliers_cp1251.csv
Импорт поставщиков завершён: создано 3, обновлено 0.
$ ./stockkeeper import products examples/products.csv
Импорт товаров завершён: создано 7, обновлено 0.
$ ./stockkeeper import stock examples/opening_stock.csv
Начальные остатки загружены документом ПН-0001: 7 позиций.

$ ./stockkeeper login storekeeper1
$ ./stockkeeper find "перчатки"
 SKU    Наименование               Ед.  Остаток  Мин.  Место
 ───────────────────────────────────────────────────────────
 A-100  Перчатки нитриловые, р. M  уп.       12    10  B-03
 A-101  Перчатки нитриловые, р. L  уп.       30    10  B-04

$ ./stockkeeper issue --to "ООО Ромашка" --sku A-100 --qty 50
Ошибка: Недостаточно товара, документ не проведён:
  A-100 «Перчатки нитриловые, р. M»: требуется 50, доступно 12

$ ./stockkeeper issue --to "ООО Ромашка" --sku A-100 --qty 5
Накладная РН-0001 проведена. Остаток A-100: 7 (ниже минимума).
Создан черновик заказа ЗП-0001 поставщику «МедСнаб»: A-100 × 50.

$ ./stockkeeper receive --supplier Канцлидер --file examples/receipt_lines.csv --ext ТН-778
Приходная накладная ПН-0002 проведена: 2 строки на сумму 17850.00.

$ ./stockkeeper login manager1
$ ./stockkeeper order approve ЗП-0001
$ ./stockkeeper order export ЗП-0001 --out zakaz.csv
$ ./stockkeeper receive --order ЗП-0001       # приход по заказу, заказ закрывается
$ ./stockkeeper report stock
$ ./stockkeeper report abc --from 2026-12-01 --to 2026-12-31

$ ./stockkeeper inventory start --out opis.csv       # заполнить столбец «Факт»
$ ./stockkeeper inventory load ИНВ-0001 opis.csv
$ ./stockkeeper inventory diff ИНВ-0001
$ ./stockkeeper inventory post ИНВ-0001

$ ./stockkeeper login admin
$ ./stockkeeper audit --limit 20
$ ./stockkeeper backup --dir backups
$ ./stockkeeper check
```

Интерактивный режим: `./stockkeeper shell`. В нём команды вводятся без префикса,
`exit` — выход.

Коды завершения: `0` — успех, `1` — ошибка данных или команды, `2` — нет прав,
`3` — ошибка базы данных.
