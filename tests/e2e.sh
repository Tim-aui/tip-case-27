#!/usr/bin/env bash
# Сквозная проверка готовой программы (а не её внутренностей): от создания базы
# до восстановления из копии. Аргументы — команда запуска:
#   tests/e2e.sh build/stockkeeper
#   tests/e2e.sh docker run --rm -i -v "$PWD/work:/data" stockkeeper
# Каталог данных задаётся E2E_DIR (по умолчанию — временный).
set -uo pipefail

[ $# -gt 0 ] || { echo "Использование: $0 КОМАНДА..." >&2; exit 64; }
CMD=("$@")
if [ $# -eq 1 ] && [ -f "$1" ]; then CMD=("$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"); fi
EXAMPLES="$(cd "$(dirname "$0")/../examples" && pwd)"
if [ -n "${E2E_DIR:-}" ]; then
    cd "$E2E_DIR" || exit 1
else
    TMP="$(mktemp -d)"
    trap 'rm -rf "$TMP"' EXIT
    cd "$TMP" || exit 1
fi
cp "$EXAMPLES"/*.csv .
failed=0

# check ОЖИДАЕМЫЙ_КОД ОЖИДАЕМЫЙ_ТЕКСТ ПАРОЛЬ команда...
check() {
    local code=$1 text=$2 password=$3 out rc
    shift 3
    out="$(printf '%s\n' "$password" | "${CMD[@]}" "$@" 2>&1)"
    rc=$?
    if [ "$rc" -ne "$code" ] || ! grep -qF -- "$text" <<<"$out"; then
        echo "ОШИБКА: $* — код $rc (ожидался $code), ожидался текст «$text». Вывод:"
        echo "$out"
        failed=1
    else
        echo "ок: $*"
    fi
}

check 0 "StockKeeper ${E2E_VERSION:-}" "" version
check 1 "stockkeeper init"      ""       stock
check 0 "Создана база"          admin123 init
check 1 "Неверный логин"        wrong    login admin
check 0 "Администратор"         admin123 login admin
check 0 "Менеджер"              mgr123   user add manager1 --role manager
check 0 "Вход выполнен"         mgr123   login manager1
check 2 "Доступ запрещён"       ""       user list
check 0 "создано 3"             ""       import suppliers suppliers_cp1251.csv
check 1 "строка 4"              ""       import products bad_products.csv
check 0 "создано 7"             ""       import products products.csv
check 0 "ПН-0001"               ""       import stock opening_stock.csv
check 0 "Перчатки"              ""       find ПЕРЧАТКИ
check 1 "доступно 12"           ""       issue --to "ООО Ромашка" --sku A-100 --qty 50
check 0 "Остаток A-100: 7"      ""       issue --to "ООО Ромашка" --sku A-100 --qty 5
check 0 "22500.00"              ""       order show ЗП-0001
check 0 "zakaz.csv"             ""       order export ЗП-0001 --out zakaz.csv
grep -qF "Перчатки" zakaz.csv || { echo "ОШИБКА: в zakaz.csv нет товара"; failed=1; }
check 0 "Вход выполнен"         admin123 login admin
check 0 "Резервная копия"       ""       backup --dir bk
copy="$(echo bk/*.db)"
check 0 "Вход выполнен"         mgr123   login manager1
check 0 "Остаток A-100: 0"      ""       issue --to "ООО Ромашка" --sku A-100 --qty 7
check 0 "Вход выполнен"         admin123 login admin
check 0 "База восстановлена"    ""       restore "$copy" --yes
check 1 "Требуется вход"        ""       stock
check 0 "Вход выполнен"         admin123 login admin
check 0 "Остаток:          7"   ""       product show A-100
check 0 "Проверка пройдена"     ""       check

[ "$failed" -eq 0 ] && echo "Сквозная проверка пройдена."
exit "$failed"
