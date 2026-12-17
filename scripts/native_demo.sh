#!/usr/bin/env bash
#
# Демонстрация адаптивного цикла на µBPF (RIOT native), БЕЗ перезапуска RIOT:
#
#   1. v1 static        — исходная логика обработки (после дрейфа «врёт»)
#   2. drift_cusum      — детектор дрейфа фиксирует изменение
#   3a. proc_static_b22 — адаптация №1: та же логика, новые параметры модели
#   3b. proc_recal      — адаптация №2: новый алгоритм (перекалибровка)
#   4. drift_err        — смена детектора (для дрейфа дисперсии)
#
# Каждая программа грузится в ОДИН И ТОТ ЖЕ слот — это и есть замена логики
# «на лету». Для каждого шага логируются: размер .text, время deploy и
# execute (сквозное, со стороны хоста), ответ устройства.
#
# Перед запуском:
#   - в другом терминале: cd $MICRO_BPF/micro-bpf-server && make BOARD=native term
#   - заполнен scripts/ubpf.env (см. ubpf.env.example)
#   - собраны программы: make bpf
#
# Использование:  scripts/native_demo.sh [число_повторов]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ENV="$ROOT/scripts/ubpf.env"
[[ -f "$ENV" ]] || { echo "нет $ENV — скопируйте ubpf.env.example и заполните"; exit 1; }
# shellcheck source=/dev/null
source "$ENV"
grep -q REPLACE_ME <<<"$RIOT_IP" && { echo "заполните RIOT_IP в $ENV"; exit 1; }

REPEAT="${1:-5}"
OUT="$ROOT/results/native_runs.csv"
mkdir -p "$ROOT/results"
echo "step,program,text_bytes,rep,deploy_ms,execute_ms,response,execute_jit_ms,response_jit" > "$OUT"

ms() { date +%s%3N; }
fill() { local s="${1//\{file\}/$2}"; echo "${s//\{slot\}/$SLOT}"; }

step() {
    local n="$1" prog="$2" what="$3"
    local obj="$ROOT/build/bpf/$prog.o"
    [[ -f "$obj" ]] || { echo "нет $obj — выполните make bpf"; exit 1; }
    local size; size=$(llvm-size -A "$obj" | awk '$1==".text"{print $2}')
    echo
    echo "=== шаг $n: $prog ($size Б) — $what"
    for rep in $(seq 1 "$REPEAT"); do
        local t0 t1 t2 resp
        t0=$(ms)
        # shellcheck disable=SC2046
        $UBPF_CLI $(fill "$DEPLOY_ARGS" "$obj") > /tmp/ubpf_deploy.log 2>&1 \
            || { echo "deploy упал, см. /tmp/ubpf_deploy.log"; cat /tmp/ubpf_deploy.log; exit 1; }
        t1=$(ms)
        # shellcheck disable=SC2046
        resp=$($UBPF_CLI $(fill "$EXECUTE_ARGS" "$obj") 2>&1 | tail -1)
        t2=$(ms)
        local tj=0 respj=""
        if [[ -n "${EXECUTE_ARGS_JIT:-}" ]]; then
            local t3; t3=$(ms)
            # shellcheck disable=SC2046
            respj=$($UBPF_CLI $(fill "$EXECUTE_ARGS_JIT" "$obj") 2>&1 | tail -1)
            tj=$(( $(ms) - t3 ))
        fi
        printf '  повтор %d: deploy %4d мс, execute %4d мс, ответ: %s\n' \
            "$rep" $((t1 - t0)) $((t2 - t1)) "$resp"
        [[ -n "${EXECUTE_ARGS_JIT:-}" ]] && printf '            JIT: execute %4d мс, ответ: %s\n' "$tj" "$respj"
        echo "$n,$prog,$size,$rep,$((t1 - t0)),$((t2 - t1)),\"${resp//\"/\'}\",$tj,\"${respj//\"/\'}\"" >> "$OUT"
    done
    echo "  расшифровка: $(python3 "$ROOT/scripts/decode_result.py" "$prog" "$resp")"
}

step 1  proc_static     "исходная логика v1 (статическая модель)"
step 2  drift_cusum     "детектор CUSUM: есть ли дрейф и когда"
step 3a proc_static_b22 "адаптация параметров: B0 = 22.0"
step 3b proc_recal      "адаптация алгоритма: перекалибровка онлайн"
step 4  drift_err       "смена детектора на ERR (видит и рост шума)"
step 5  proc_static     "откат (rollback) на исходную логику v1"

echo
echo "RIOT не перезапускался; все версии логики прошли через слот $SLOT."
echo "лог замеров: $OUT"
