# IRIX 6.5.7m на HexyCore IP63

Платформа — Tang Primer 20K Dock, MIPS II O32 big-endian, 96 МГц, 128 МиБ DDR3.
Для работы на плате нужен **многопользовательский образ** с IDO 7.1, SDK 2.0L
и двумя терминалами. Если карта уже подготовлена, переходите к
[загрузке с microSD](TANG.md).

## Сборка на Linux и macOS

Подготовьте [инструменты сборки ядра](../n64/ido/README.md#inputs)
и [программ IRIX 6.5](../n64/dev/README.md#irix-65), Python 3.11+
и исходники HexyCore в `../pmax`. Для другого пути задайте `export PMAX=/path/to/HexyCore`.
Выполняйте команды из корня репозитория.

1. Соберите [полный SDK](../n64/dev/USB.md#inputs) командой `make -j6 usb-rootfs65`.
   Этот шаг можно пропустить, если `irix.efs` и `root.proto` в `out/dev/usb-irix65/`
   собраны вместе из текущей версии проекта. Для другого каталога задайте `IP63_FULL_SDK`.
2. Соберите IP63 и сравните содержимое готового образа с SDK.

```sh
make -j6 ip63-check-multi
```

Результат — `out/ip63/multi/root.efs`, образ раздела EFS на 1 ГиБ.
[Сборщик](efs/full.py) берёт из SDK программы, учётные записи и запуск служб,
подставляет ядро IP63, устройства и `te0`. [Проверка](efs/check-multi.py)
сверяет также права, ссылки, `/unix` и [флаги автозапуска служб](TANG.md#автозапуск-служб).
Чтобы отключить Telnet и FTP в новом образе, на первом шаге выполните
`make -j6 usb-rootfs65 CHKCONFIG_OFF=inetd`, затем пересоберите IP63.
Сборка не обращается к плате. Чтобы обновить раздел в самой плате,
используйте [rescue в ОЗУ](rescue/README.md).

## Работа с ядром

| Команда | Результат |
| --- | --- |
| `make ip63-host-test` | Проверки арифметики, SPI, SD DMA, звука и клавиатуры без сборки IRIX |
| `make ip63-kernel` | ELF с символами `out/ip63/out/unix.ip63` и карта `out/ip63/kernel.map` |
| `make ip63-check` | Минимальная EFS, тесты хоста, проверка ABI, инструкций и содержимого образа |
| `make ip63-multi` | Полный образ из готового SDK без дополнительного сравнения |
| `make ip63-rescue` | [Загрузка в ОЗУ и обновление EFS по сети](rescue/README.md) |
| `make ip63-rescue-test` | Проверка передачи и обратных подтверждений без платы |

`make ip63` собирает **тестовую** `out/ip63/root.efs` на 16 МиБ с `/unix`
из `out/ip63/out/unix.sd`. В ней у root пустой пароль. Используйте её только
на изолированном стенде. Для `ip63-check` полный SDK не нужен.

На SDHC и SDXC ядро автоматически включает DMA, если его поддерживает
контроллер. За одну команду оно читает или пишет от 2 до 32 секторов
в физически непрерывном буфере с выравниванием 512 байт. Для одиночных
секторов, неподходящих буферов и прежних битстримов остаётся программный
обмен через SPI. При загрузке ядро опрашивает контроллер, затем ждёт
прерывания на общей с UART линии IP2. Этот же драйвер использует rescue.

## Где искать код

[Правила сборки](ido/board.mk) адаптируют общие патчи IP64 в рабочей копии.
Изменения для MIPS II находятся в [patches/](patches/). Ядро стартует
с адреса `0x80020000` в [entry.s](entry.s) и разбирает параметры BIOS
в [early.c](early.c). [slots.sh](ido/slots.sh) задаёт смещение +4 для
младшего слова в восьмибайтовом слоте регистра.

| Интерфейс | Реализация |
| --- | --- |
| SD и корень EFS, запись при `rootrw=1` | [sd.c](ip63/sd.c), [spi.c](ip63/spi.c), [DMA](ip63/sd-dma.h), [очередь](ip63/sd-queue.h) |
| UART и экранный терминал | [STREAMS](../n64/common/ipcu.h), [uart.c](ip63/uart.c) |
| `/dev/fb0`, курсор и Blitter | [hxfb.c](ip63/hxfb.c) |
| `/dev/kbd0` и `/dev/mouse0`, события PS/2 | [hxinput.c](ip63/hxinput.c) |
| Прямой PCM `/dev/audio` или KDSP `/dev/hdsp` | [hxpcm.c](ip63/hxpcm.c), [hxkdsp.h](ip63/hxkdsp.h) |
| Ethernet `te0` и RX DMA | [hxnet.c](ip63/hxnet.c) |

Структуры и ioctl определены в [hx.h](ip63/hx.h), примеры вызовов есть
в [hxcheck.c](user/hxcheck.c) и [инструкции для стенда](tang/README.md).

## Проверка в Verilator

`make ip63-bundle-peripherals` создаёт `out/ip63/peripherals.tgz`
с минимальной EFS. Распакуйте его в пустой каталог на Linux с Verilator,
g++, GNU Make, mtools и Python. Укажите абсолютные пути к HexyCore и сборке RTL.
В каталоге HexyCore выполните `make sim` и `make -C bios both`. По умолчанию тест берёт
ПЗУ из `$WORKSPACE/build/tang-dock/firmware/monitor.hex` и BE BIOS из
`$PMAX/build/bios/HEXYBE.BIN`. Если при сборке HexyCore задан `OUT`, передайте
этот каталог через `TANG_OUT`.
Если заголовки Verilator лежат вне `~/Work/FPGA/toolchains/tang-sim/usr/share/verilator/include`,
задайте `VERILATOR_INCLUDE`.
При подготовке карты и перед запуском [проверка](tests/image.py) побайтно
сравнивает BIOS на карте с текущим `HEXYBE.BIN` из HexyCore. После пересборки
BIOS повторите `bash run.sh prepare`.

```sh
export PMAX=/path/to/HexyCore
export WORKSPACE=/path/to/rtl
bash run.sh prepare
bash run.sh mixed
```

`mixed` проверяет UART, экран, PS/2, звук и Ethernet на 100 Мбит/с.
Другие режимы [run.sh](tests/suite.sh) — `bare` без PS/2 и сети, `local`
с клавиатурой, мышью и сетью 10 Мбит/с, `key100` без мыши на 100 Мбит/с.
Каждый запуск создаёт одноимённый каталог с `uart.log`, `events.log` и `rtl.log`.
При успехе [проверка](tests/verify.py) печатает `PASS IP63`.
`card.img` предназначен только для модели.
