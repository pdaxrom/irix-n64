# IRIX 6.5.7m для HexyCore IP63

Этапы 0–10.10. Цель — интерактивный
single-user shell в Verilator с загрузкой ядра и корневой EFS с одного
файлового образа SD. Эти проверки выполняются без обращения к плате.
После базовой загрузки согласованы [этапы 10.1–10.10, периферия и hinv](PERIPHERALS.md).
Отдельно согласована [установка полной EFS с IDO и SDK](SD.md) через
BIOS по UART с выделением раздела swap. Для [этапа 11](STAGE11.md)
одобрен ручной запуск с p20 на Tang с сохранением Flash и автозагрузки.

## Аппаратный контракт

Ориентир — ../pmax, коммит 2d53784, docs/irix-bsp-ru.md и docs/irix-cpu-ru.md.
IP63_O32, CPU_IP63=63, uname -m выдаёт IP63. Tang Primer 20K Dock,
big-endian MIPS II, O32, один CPU 96 МГц, Count 48 МГц, COP1 FR=0.
CP0 R4K с 32 парами TLB, ASID 8 бит, страницы 4 КиБ, PageMask=0.
128 МиБ DDR3, кэши по 8 КиБ со строкой 16 байт, D write-through.
IP64 остаётся платформой Nintendo 64. Общие инструменты IDO, lboot,
генератор assym.h, EFS и пользовательскую систему 6.5 используем повторно.
Исходники orig/ не редактировать. Накладывать патчи в out/ip63/.
Исходники IP63, сценарии и тесты хранить в hexy/.

## Этапы и приёмка

0. Аудит. Сгруппировать MIPS III, CP0, CACHE и COP1 по файлам и символам.
   База IP64 — 699 кодировок III и 429 привилегированных операций. Проверять
   ABI, endian, сегменты и фактические инструкции итогового ELF.
1. Сборка. Ввести IP63_O32, IP63.h, system, master.c, assym.h и ip63.ld.
   IDO C и ассемблер MIPS II O32, SP, R4000, _PAGESZ=4096. Исключить
   периферию N64. Сохранить отдельную сборку IP64.
2. Ранний старт. Статический ELF32 BE с entry 0x80020000, вся память
   сегментов в PA [0x20000,0x02f00000). Сохранить a0–a3, установить sp/gp,
   проверить BSS и bootinfo 0xa001fc00, скопировать argv/envp до повторного
   использования BIOS. Оставить нижние 128 и верхние 512 КиБ. Проверить
   UART, векторы, TLB и кэш. Получить IP63 EARLY PASS через BIOS и EFS.
3. MIPS II. Проверить C/asm смещения eframe, PCB, save/resume, HI/LO,
   syscall и сигналы. Сохранить 64-битные слоты с явной обработкой слов
   BE. Убрать LD/SD, 64-битные сдвиги, DMFC/DMTC, FR=1, LLD/SCD.
   Реализовать парную арифметику O32 и UP-атомики обычной памяти.
   Собрать unix.ip63 и проверить ISA, включая библиотечные функции.
4. CP0 и VM. Уникальные невалидные VPN2, два G на глобальную пару, Wired
   для PDA, ASID, refill, Invalid, Mod, K2. Векторы 0x80000000/0x80000180,
   ERET, диагностика Cause/Status/EPC/BadVAddr/EntryHi/Lo/Context/SP/RA.
   CacheCtl 0xb0030024 с SYNC, без TagLo/Hi и циклов CACHE по строкам.
   Проверить BREAK, refill, смену ASID и user→syscall→kernel.
5. Ядро. mlsetup, getargs, PDA, память, hwgraph, inventory, main и scheduler.
   Count/Compare на IP7, UART на IP2, остальные аппаратные линии маскировать.
   Проверить переход Count через ноль и продвижение lbolt до mountroot.
6. COP1. FR=0, 32 FPR, чётный хранит младшее слово double, FCSR, CpU/FPE,
   смена владельца и сигналы. Два процесса должны сохранять независимые
   значения FP и округление между переключениями.
7. Консоль. Ранний UART polling 115200 8N1, затем STREAMS с RX IRQ,
   stty_ld и /dev/console, syscon, systty, tty, null, zero. Проверить
   echo, stty, Ctrl-C и Ctrl-D.
8. SD и EFS. Опрос SPI 0xb0018000, 512 байт, учесть LE слова RX, таймауты,
   MBR/EBR и границы. Зарегистрировать блочное устройство, root из argv[0]
   с переопределением root=sd0pN. Смонтировать EFS только для чтения.
   Запись с гостя на SD запрещена. Проверить нулевое число записей.
9. Образ. FAT16 p1 с HEXYBE.BIN, HEXYBE.CFG, SD0P2.ENV и чистая EFS p2
   от первого сектора раздела, начальный размер 16 МиБ. /unix — обычный
   файл. kernname=/unix, initstate=s. Использовать O32 bin/lib и rld
   из out/dev/irix65. /var — 2 МиБ в RAM, /tmp доступен для записи.
10. Интеграция. Сначала статический пользовательский ELF с write/exit и
    fork/wait. Затем /lib/libc.so.1 → __exec_rld → /lib/rld (0x0fb60000),
    PID 1 /sbin/init, inittab, sulogin, /sbin/sh. В Verilator пройти цепочку
    ROM → BIOS → sd0p2:/unix → IRIX → EFS → интерактивный UART. Проверить
    uname -m (IP63), uname -a, ls -l /, ls -l /sbin, cat /etc/inittab,
    echo, date, stty -a, запись и чтение /var/test, ls /sbin | wc -l,
    sleep 2, сигналы и работу дольше оборота Count. Сверить журнал и SD.
    Перед выходом на плату выполнить [этапы 10.1–10.10](PERIPHERALS.md).
    Проверить новый `HEXYBE.BIN` из `9d84e03`, видео, Blitter, курсор,
    PS/2, PCM, Ethernet и `hinv` в Verilator на едином образе IRIX.
11. Проверить три загрузки на Tang с установленным владельцем BE во Flash
    и корнем `sd0p20`. Запись из IRIX на SD, multiuser и подключение swap
    остаются вне плана.

## Контроль результата

Обновлять README.md рядом с планом по фактическим проверкам. Диагностический
ELF и синтетический UART-маркер сами по себе не подтверждают запуск IRIX.

## Статус в Verilator

Этапы 0–10 доведены до интерактивного single-user shell с EFS на
виртуальной SD. Пройдены холодная загрузка, проверка команд и длительный
тест с естественным переполнением Count. [Результаты и воспроизведение](README.md).
[Этапы 10.1–10.10](RESULTS.md) прошли четыре прогона одного ядра с новым BE
BIOS, проверкой `hinv` и совместной нагрузкой на 100 Мбит/с. На
[полной EFS](SD.md) в модели собрана и запущена программа с IDO.
На физическую SD через BIOS по UART записан корень p20 и выделен резерв
swap p21. [Протокол этапа 11 на Tang](TANG.md) включает обновление
только `/unix` в p20 после проверки в RAM.
