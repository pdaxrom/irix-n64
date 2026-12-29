# Gowin для HexyCore HXR1

Проверен [MAC с кольцом RX](TE0-HXR1.md) в составе Tang Primer 20K Dock.
Профиль совпадает с [предыдущими сборками R4K](../../pmax/docs/irix-cpu-ru.md).
Один MIPS II с аппаратным COP1, R4K, DVI, PT8211, DDR3 и Ethernet.
Целевая частота CPU 96 МГц, RMII 50 МГц. Устройство GW2A-LV18PG256C8/I7
ревизии C. Gowin Education 1.9.11.03, сборка 81398.

Синтез, размещение, трассировка и статический анализ выполнены на
Linux-стенде. Проект PMAX взят из рабочего дерева Mac с HXR1.
[Контрольные суммы 60 файлов](../out/ip63/te0/gowin-hxr1/sources.sha256)
сверены на стенде. Оба `monitor.hex` побайтно совпали с предыдущими ПЗУ
соответствующего порядка байтов. Плата, SD, Flash и автозагрузка не менялись.

## Итог размещения и трассировки

| Показатель | BE | LE |
| --- | ---: | ---: |
| TANG_PLACE / TANG_ROUTE | 1 / 2 | 1 / 0 |
| Logic из 20 736 | 18 718 | 18 675 |
| LUT, без ALU | 14 690 | 14 646 |
| ALU | 2 942 | 2 943 |
| RAM16 | 181 | 181 |
| Регистры с I/O из 16 173 | 10 829 | 10 829 |
| CLS из 10 368 | 10 032 | 10 019 |
| BSRAM из 46 | 43 | 43 |
| DSP из 24 | 7 | 7 |
| Выводы из 207 | 88 | 88 |
| Fmax CPU при цели 96 МГц | 97,502 | 96,176 |
| Fmax RMII при цели 50 МГц | 60,346 | 56,626 |
| Fmax ddr_clk при цели 99,562 МГц | 103,240 | 99,924 |
| Запас setup, нс | +0,161 | +0,019 |
| Запас hold, нс | +0,076 | +0,074 |
| Нарушения setup / hold | 0 / 0 | 0 / 0 |
| Запас recovery / removal, нс | +6,187 / +0,971 | +6,808 / +1,145 |
| Запас по ширине импульса, нс | +3,259 | +3,259 |

Самый дефицитный ресурс — секции CLS. Свободны 336 в BE и 349 в LE.
Относительно предыдущих сборок занято дополнительно 308 и 356 CLS,
608 и 632 LUT, по 589 регистров и 28 RAM16. Расход BSRAM и DSP прежний.

На BE худший путь setup проходит от `use_imm_s0/Q` до `evaluated_trap_s0/D`.
На LE он идёт от `ex_word_29_s0/Q` ко входу `ADA[4]` памяти регистров COP1.
Худшие пути hold в обоих вариантах идут от `rx_bytes` в блок памяти RX.
Запасы на ограничениях максимальной задержки CPU → RMII и RMII → CPU
составили +19,163 и +8,247 нс у BE, +18,063 и +7,715 нс у LE.
Минимальные задержки проверены с запасами +0,880 и +3,667 нс у BE,
+0,880 и +3,677 нс у LE.

Начальная трассировка LE с параметрами 1 / 2 дала 231 нарушение setup,
худший запас −3,378 нс на пути от `ex_word_2` к `evaluated_trap`.
Переход на 1 / 0 при тех же исходниках и ограничениях дал положительный
запас. При изменениях RTL или настроек требуется новая проверка.
Особенно мал запас LE в 19 пс.

Для LE изменение fanout на маршруте 2 не улучшило результат.
Вариант 0 / 2 оставил 237 несоединённых цепей. Три дополнительных
прогона с маршрутом 1 остановлены на этапе трассировки после получения
двух проверенных битстримов. Их результаты в таблицу не включены.

В отчёте Gowin активны 27 ограничений [dock.sdc](../../pmax/boards/tang-primer-20k-dock/dock.sdc).
Проверка setup выполнена для медленного угла 0,95 В при 85 °C, hold для быстрого
1,05 В при 0 °C. Значение Fmax относится к `system_clk`. Для `serial_clk`
Gowin не нашёл путей для расчёта отдельной Fmax. Остались четыре прежних
предупреждения CK3000 о связях автоматически созданных тактовых сигналов
DDR, CPU и видео. Статический анализ оценивает пути в пределах SDC.
Для проверки синхронизации асинхронных сигналов и работы реального PHY
нужны отдельные проверки.

## Воспроизведение на Linux

Из корня PMAX с [проверенной ревизией Sipeed](../../pmax/firmware/Makefile.tang)
и исходниками HXR1, без внешнего ELF. Для повторного запуска выбрать
новый каталог `OUT`. Переменная `TANG_ROUTE` задаётся отдельно для BE и LE.

```sh
export CPU_CROSS="$HOME/.local/n64_inst/bin/mips64-elf-"
export GOWIN_EDA="$HOME/Work/FPGA/toolchains/gowin/IDE"
build=$(mktemp -d "$HOME/Work/FPGA/irix-ip63/hxr1-XXXXXX")
TANG_PLACE=1 TANG_ROUTE=2 make -f firmware/Makefile.tang ENDIAN=big \
    TANG_MIPS2=1 TANG_HW_FPU=1 TANG_R4K=1 TANG_HDMI_AUDIO=0 \
    OUT="$build/dock" gowin timing-check
TANG_PLACE=1 TANG_ROUTE=0 make -f firmware/Makefile.tang ENDIAN=little \
    TANG_MIPS2=1 TANG_HW_FPU=1 TANG_R4K=1 TANG_HDMI_AUDIO=0 \
    OUT="$build/dock" gowin timing-check
```

Сверка уже собранных артефактов из корня IRIX выполняется командой
`bash out/ip63/te0/gowin-hxr1/check.sh`.
[Результат сверки](../out/ip63/te0/gowin-hxr1/checked.txt) включает
проверку SHA-256, параметров процессора, счётчиков нарушений и путей.

| Профиль | Битстрим | Размещение | Тайминги | SHA-256 |
| --- | --- | --- | --- | --- |
| BE | [FS](../out/ip63/te0/gowin-hxr1/be/impl/pnr/hexy_tang_dock.fs) | [PnR](../out/ip63/te0/gowin-hxr1/be/impl/pnr/hexy_tang_dock.rpt.txt) | [STA](../out/ip63/te0/gowin-hxr1/be/impl/pnr/hexy_tang_dock_tr_content.html) | [Суммы](../out/ip63/te0/gowin-hxr1/be/SHA256SUMS) |
| LE | [FS](../out/ip63/te0/gowin-hxr1/le/impl/pnr/hexy_tang_dock.fs) | [PnR](../out/ip63/te0/gowin-hxr1/le/impl/pnr/hexy_tang_dock.rpt.txt) | [STA](../out/ip63/te0/gowin-hxr1/le/impl/pnr/hexy_tang_dock_tr_content.html) | [Суммы](../out/ip63/te0/gowin-hxr1/le/SHA256SUMS) |
