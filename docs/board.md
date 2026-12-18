# Замеры на плате Black Pill (STM32F411, Cortex-M4)

Цель (по методичке, п. 6): повторить шаги на железе и сравнить
**µBPF interpreter / µBPF JIT / нативный код** по размеру OTA, задержке, RAM
и возможности отката (rollback).

В RIOT плата называется `weact-f411ce`, прошивается по USB (DFU).

Каждый шаг начинается из корня репозитория `ubpf-drift-edge`. µBPF подключён
сабмодулем в `third_party/micro-bpf`.

## Шаг 0. Инструменты (один раз)

```bash
sudo apt install gcc-arm-none-eabi dfu-util
sudo usermod -aG dialout $USER            # доступ к /dev/ttyACM*, потом перелогиниться
rustup target add thumbv7em-none-eabihf   # сервер µBPF частично на Rust
```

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
cd board/native_bench
make BOARD=weact-f411ce flash term
```

Печатает CSV: `program,result,min_us,avg_us`. Результаты должны совпасть
с эталоном (2061, 2051, 2051, 7224134991874, 34359738370). Сохранить вывод
в `results/board_native.csv`. Размер прошивки:

```bash
arm-none-eabi-size bin/weact-f411ce/ubpf_native_bench.elf
```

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
