# Замеры на плате Black Pill (STM32F411, Cortex-M4)

Цель (по методичке, п. 6): повторить шаги на железе и сравнить
**µBPF interpreter / µBPF JIT / нативный код** по размеру OTA, задержке, RAM
и возможности отката (rollback).

В RIOT плата называется `weact-f411ce`, прошивается по USB (DFU).

Каждый шаг начинается из корня репозитория `ubpf-drift-edge`. µBPF подключён
сабмодулем в `third_party/micro-bpf`.

## Шаг 0. Инструменты (один раз)

```bash
git submodule update --init --recursive   # µBPF и RIOT
sudo apt install gcc-arm-none-eabi dfu-util clang llvm rustup python3-serial
sudo usermod -aG dialout $USER            # доступ к /dev/ttyACM*, потом перелогиниться
rustup toolchain install stable --profile minimal -t thumbv7em-none-eabihf
```

Новая плата определяется как `0483:572a WeAct Studio HID Bootloader`. Это заводской
загрузчик, прошивка RIOT его стирает. DFU зашит в сам чип и доступен всегда.

Вход в загрузчик (нужен только для самой первой прошивки): зажать BOOT0,
нажать и отпустить NRST, отпустить BOOT0. Проверка:
`lsusb | grep -i dfu` → `0483:df11 ... DFU Mode`.

## Шаг 1. Проверка платы: hello-world

```bash
cd third_party/micro-bpf/RIOT/examples/hello-world      # или examples/basic/hello-world
make BOARD=weact-f411ce flash term
```

Ожидаемо: `Hello World!` в консоли. Если `term` не подключился —
переподключить плату и `make BOARD=weact-f411ce term`.

## Шаг 2. Нативный baseline на плате (без сети)

```bash
make -C board/native_bench
scripts/board_run.py board/native_bench/bin/weact-f411ce/ubpf_native_bench.bin \
    --send g --until '# done'
```

`board_run.py` сам переводит плату в DFU, прошивает и читает вывод. Бенчмарк ждёт
символ `g`: RIOT отбрасывает вывод в USB, пока порт никто не открыл.

## Шаг 2а. Интерпретатор, JIT и нативный код (без сети)

```bash
make -C board/ubpf_bench                # JIT с исправлениями
make -C board/ubpf_bench JIT=upstream   # штатный JIT µBPF
scripts/board_run.py board/ubpf_bench/bin/weact-f411ce/ubpf_bench_fixed.bin --timeout 1
scripts/board_compare.py --csv results/board_ubpf_fixed.csv
scripts/board_ota.py --csv results/board_ota.csv      # горячая замена и откат по USB
```

Результаты и ограничения JIT: `docs/experiments.md`, раздел E6.

## Шаг 3. Сервер µBPF на плате

У Black Pill нет сетевого интерфейса, а программы приходят по сети.
Добавляем сетевую карту поверх USB (CDC-ECM). В `micro-bpf-server/Makefile`
рядом с блоком для `nucleo-f446re`:

```make
ifeq ($(BOARD), weact-f411ce)
  USEMODULE += usbus_cdc_ecm
endif
```

Сборка и прошивка:

```bash
cd third_party/micro-bpf/micro-bpf-server
make BOARD=weact-f411ce flash term
```

Если сборка падает — сохранить вывод целиком (`make ... 2>&1 | tee build.log`).

Размер прошивки (для сравнения с размером OTA-обновления):

```bash
arm-none-eabi-size bin/weact-f411ce/micro_bpf_server.elf
```

## Шаг 4. Сеть хост ↔ плата

```bash
ip link            # появится новый интерфейс (usb0 / enx...)
sudo ip link set <iface> up
```

В RIOT shell на плате: `ifconfig` → адрес `fe80::...`. Проверка:
`ping -6 fe80::...%<iface>`.

## Шаг 5. Замеры деплоя, выполнения, JIT и отката

В `scripts/ubpf.env`: `TAP_IF=<iface>`, `RIOT_IP=<адрес платы>`, задать
`EXECUTE_ARGS_JIT` (флаг выбора JIT взять из `cargo run -- execute --help`).

```bash
cd <корень репозитория>
make bpf
scripts/native_demo.sh 5
```

Результат: `results/native_runs.csv` — по каждому шагу время deploy,
execute (интерпретатор), execute (JIT) и ответ устройства. Шаг 5 сценария —
откат на исходную логику v1.

RAM: в RIOT shell команда `ps` (стеки потоков), плюс колонки `data`/`bss`
из `arm-none-eabi-size`.

## Что получится в отчёте

| Метрика | Источник |
|---|---|
| Размер OTA: программа vs полная прошивка | `.text` из `results/bpf_programs.csv` vs `arm-none-eabi-size` |
| Время: interpreter / JIT / native | `native_runs.csv` и `board_native.csv` |
| RAM | `arm-none-eabi-size`, `ps` |
| Rollback | шаг 5 `native_demo.sh`: время повторной загрузки v1 |
