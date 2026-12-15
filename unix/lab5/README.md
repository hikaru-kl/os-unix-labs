# Лабораторная работа: имитатор `/dev/zero` (модуль ядра Linux)

Блочное устройство `/dev/zerodev`, которое обслуживает только чтение и забивает весь переданный буфер нулями.

## Среда выполнения

| Параметр | Значение |
|---|---|
| ОС | Windows + WSL 2, Ubuntu |
| Ядро | `6.18.58.1-microsoft-standard-WSL2` (штатное ядро WSL 2) |
| Опции ядра | `CONFIG_MODULES=y`, `CONFIG_MODVERSIONS=y` |
| Исходники ядра | `microsoft/WSL2-Linux-Kernel`, ветка `linux-msft-wsl-6.18.58.1` (клон с `--depth 1`) |
| Режим обработки | синхронный, очередь blk-mq |

## Как устроен модуль

- `register_blkdev` получает номер major.
- `blk_mq_alloc_tag_set` и `blk_mq_alloc_disk` создают очередь blk-mq и связывают с ней `gendisk`.
- Запросы приходят в `zero_queue_rq`. Для чтения буфер обнуляется через `memzero_page` в цикле по сегментам, и запрос сразу завершается через `blk_mq_end_request`.
- `set_capacity` объявляет размер в 1 ГиБ, память под него не выделяется.
- `set_disk_ro` помечает диск как «только чтение», поэтому открыть его на запись нельзя.
- При выгрузке `del_gendisk` останавливает новые запросы, после чего освобождаются остальные ресурсы.

Под ядро 6.18 в коде пришлось изменить две вещи:

- `blk_mq_alloc_disk(&tag_set, NULL, NULL)` принимает три аргумента (с 6.9);
- флаг `BLK_MQ_F_SHOULD_MERGE` удалён (с 6.14), поэтому `tag_set.flags = 0`.

## Сборка и запуск

```bash
make LOCALVERSION=
sudo insmod --force zerodev.ko
grep zerodev /proc/devices      # узнать major (у меня 252)
# узел /dev/zerodev создаёт udev; если его нет: sudo mknod /dev/zerodev b <major> 0
```

Проверка:

```bash
sudo dd if=/dev/zerodev bs=4k count=4 | hexdump -C   # одни нули
sudo dd if=/dev/zerodev bs=1M count=10 | wc -c       # 10485760
echo test | sudo dd of=/dev/zerodev                  # Permission denied
sudo rmmod zerodev
```

## Результаты

- Чтение возвращает только нули (`hexdump` показал одни `00`).
- `dd bs=1M count=10` вернул ровно 10485760 байт.
- Запись завершается ошибкой `Permission denied`: диск помечен read-only, и ядро отклоняет открытие на запись до того, как запрос попадёт в очередь.
- `rmmod` проходит без ошибок, в `dmesg` нет oops и предупреждений от модуля.

## Проблемы, которые встретились при реализации (тяжело..)

### 1. `No rule to make target 'modules'`

В `/usr/src/linux-headers-...` нет ядерного `Makefile`: штатное ядро WSL 2 не поставляется с заголовками для сборки модулей. Решение: склонировать `WSL2-Linux-Kernel` нужной версии, взять конфиг из `/proc/config.gz` (`zcat /proc/config.gz > .config`) и выполнить `make olddefconfig && make modules_prepare`. В `Makefile` лабы указан `KDIR := $(HOME)/WSL2-Linux-Kernel`.

### 2. Ошибки `modpost`: `blk_mq_end_request undefined` и другие

Модуль компилировался, но `modpost` не нашёл файл `Module.symvers`. Он создаётся только полной сборкой ядра, а `modules_prepare` его не делает.

### 3. Полная сборка ядра и `Read-only file system`

Сборка ядра целиком (`make -j$(nproc)`) закончилась множеством ошибок компилятора. Причина была в строке `error writing to /tmp/...: Read-only file system`: ext4 внутри WSL перешла в режим «только чтение», вероятнее всего из-за нехватки места на диске C: (сборка ядра занимает много гигабайт). Остальные ошибки были следствием, а WSL пришлось переустановить.

### 4. После переустановки: `Invalid module format` из-за `+` в версии

Модуль собирался с `vermagic: 6.18.58.1-microsoft-standard-WSL2+`, а ядро работает как `...WSL2` (без плюса). Плюс добавляет скрипт `setlocalversion`, потому что клон сделан с `--depth 1` без тегов. Файл `.scmversion` не помог.

Помогла пустая `LOCALVERSION`, переданная в каждую команду `make`:

```bash
make LOCALVERSION= modules_prepare
make LOCALVERSION=
```

После этого `vermagic` совпал с `uname -r`.

### 5. `disagrees about version of symbol module_layout`

Вторую ошибку `Invalid module format` объяснил `dmesg`. При `CONFIG_MODVERSIONS=y` ядро сверяет контрольные суммы (CRC) символов. Ядро целиком мы не собирали, поэтому CRC в нашем `Module.symvers` не совпали с CRC запущенного ядра.

Помогла принудительная загрузка: `sudo insmod --force zerodev.ko`. Конфиг ядра взят из `/proc/config.gz`, то есть он тот же, что у запущенного ядра, поэтому раскладка структур совпадает и модуль работает корректно.

## Причины проблем

1. В штатном ядре WSL 2 нет заголовков и `Module.symvers`, поэтому внешний модуль нельзя собрать так же, как в обычном Ubuntu.
2. Клон без тегов добавлял к версии ядра суффикс `+` (исправлено через `LOCALVERSION=`).
3. Без полной сборки ядра CRC символов не совпали при включённом `CONFIG_MODVERSIONS` (обойдено через `insmod --force`).

## Taint

После `insmod --force` в `dmesg` появляются строки `module_layout: kernel tainted` и `loading out-of-tree module taints kernel`. Ядро просто помечается как tainted, на работу модуля это не влияет. Пометка сбрасывается перезапуском WSL (`wsl --shutdown`).

## Другие варианты

Можно выполнить в `~/WSL2-Linux-Kernel` полную сборку `make LOCALVERSION= -j4 modules` (нужно много места на диске и времени). Тогда появится настоящий `Module.symvers`, и модуль загрузится без `--force`. Альтернатива: виртуальная машина с обычной Ubuntu, где заголовки ставятся командой `apt install linux-headers-$(uname -r)`.
