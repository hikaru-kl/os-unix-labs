# Лабораторная работа: имитатор `/dev/zero` (модуль ядра Linux)

Блочное устройство `/dev/zerodev`, которое обслуживает только чтение и забивает весь переданный буфер нулями. Запись не поддерживается.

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
- Запросы приходят в `zero_queue_rq`. Для чтения буфер обнуляется через `memzero_page` в цикле по сегментам, запрос завершается синхронно через `blk_mq_end_request`.
- `set_capacity` только объявляет размер (1 ГиБ), память под него не выделяется.
- `set_disk_ro` помечает диск как «только чтение», поэтому открыть его на запись нельзя.
- При выгрузке сначала вызывается `del_gendisk` (останавливает новые запросы), затем освобождаются остальные ресурсы.

Под ядро 6.18 понадобились два изменения относительно более старых версий:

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
- Запись завершается ошибкой `Permission denied`: диск помечен read-only, ядро отклоняет открытие на запись ещё до очереди запросов.
- `rmmod` проходит без ошибок, в `dmesg` нет oops и предупреждений от модуля.

## Что пробовал и какие были проблемы

### 1. Первая версия через `submit_bio`

Первый вариант обходил очередь запросов. По лекции 7 блочное устройство должно работать строго через очередь blk-mq, поэтому модуль переписан на `blk_mq_ops` и `queue_rq`.

### 2. Ошибка `Makefile: missing separator`

В `Makefile` попало лишнее слово `make` из блока с командами, а рецепты были набраны не табуляциями. Файл был перезаписан через `printf` с `\t`.

### 3. `No rule to make target 'modules'`

В `/usr/src/linux-headers-...` нет ядерного `Makefile`: штатное ядро WSL 2 не поставляется с заголовками для сборки модулей. Решение: склонировать `WSL2-Linux-Kernel` нужной версии, взять конфиг из `/proc/config.gz` (`zcat /proc/config.gz > .config`) и выполнить `make olddefconfig && make modules_prepare`. В `Makefile` лабы указан `KDIR := $(HOME)/WSL2-Linux-Kernel`.

### 4. Ошибки `modpost`: `blk_mq_end_request undefined` и др.

Модуль компилировался, но `modpost` не нашёл файл `Module.symvers`. Он создаётся только полной сборкой ядра, а `modules_prepare` его не делает.

### 5. Полная сборка ядра и `Read-only file system`

Попытка собрать ядро целиком (`make -j$(nproc)`) закончилась лавиной ошибок компилятора. Настоящая причина была в строке `error writing to /tmp/...: Read-only file system`: ext4 внутри WSL перешла в режим «только чтение», вероятнее всего из-за нехватки места на диске C: (сборка ядра занимает много гигабайт). WSL пришлось переустановить, остальные ошибки были следствием.

### 6. После переустановки: `Invalid module format` из-за `+` в версии

Модуль собирался с `vermagic: 6.18.58.1-microsoft-standard-WSL2+`, а ядро работает как `...WSL2` (без плюса). Плюс добавляет скрипт `setlocalversion`, потому что клон сделан с `--depth 1` без тегов. Файл `.scmversion` не помог.

**Что помогло:** передавать пустую `LOCALVERSION` в каждую команду `make`:

```bash
make LOCALVERSION= modules_prepare
make LOCALVERSION=
```

После этого `vermagic` совпал с `uname -r`.

### 7. `disagrees about version of symbol module_layout`

Настоящую причину второй ошибки `Invalid module format` показал `dmesg`. При `CONFIG_MODVERSIONS=y` ядро сверяет контрольные суммы (CRC) символов. Мы не собирали ядро целиком, поэтому CRC в нашем `Module.symvers` не совпали с CRC запущенного ядра.

**Что помогло:** `sudo insmod --force zerodev.ko`. Конфиг ядра взят из `/proc/config.gz`, то есть он тот же, что у запущенного ядра, поэтому раскладка структур совпадает и модуль работает корректно.

## Причина проблем (коротко)

1. Штатное ядро WSL 2 не имеет заголовков и `Module.symvers`, поэтому внешний модуль нельзя собрать «как в обычном Ubuntu».
2. Из-за клона без тегов версия ядра получала суффикс `+` (исправлено `LOCALVERSION=`).
3. Из-за отсутствия полной сборки ядра не совпали CRC символов при включённом `CONFIG_MODVERSIONS` (обойдено `insmod --force`).

## Замечание о taint

После `insmod --force` в `dmesg` появляются строки `module_layout: kernel tainted` и `loading out-of-tree module taints kernel`. Это только пометка ядра, на работу модуля она не влияет. Сбрасывается перезапуском WSL (`wsl --shutdown`).

## Более чистое решение

Выполнить в `~/WSL2-Linux-Kernel` полную сборку `make LOCALVERSION= -j4 modules` (нужно много места на диске и времени), после чего будет настоящий `Module.symvers` и загрузка без `--force`. Альтернатива: виртуальная машина с обычной Ubuntu, где заголовки ставятся командой `apt install linux-headers-$(uname -r)`.
