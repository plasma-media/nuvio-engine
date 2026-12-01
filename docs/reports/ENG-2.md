# ENG-2: несколько потоков одного торрента

Дата: 2026-12-01. База: `6bbbe03` (main после ENG-1). Локальная ветка ENG-2;
изменения UPnP/NAT-PMP (ENG-3) не входят в патч. Публичный C ABI не изменён.

## Реализация

- `register_stream` сохраняет существующие маршруты торрента: каждый `prepare`
  возвращает собственный случайный stream ID и URL `http://127.0.0.1:PORT/stream/ID`.
  Существующий HTTP Range и проверка loopback остаются в общем HTTP сервере.
- Незавершённые prepare одного торрента накапливаются до ответа libtorrent о
  файловых приоритетах. Файлы разрешаются один раз; выбор скачиваемых кусков
  далее задаёт объединённый piece plan. Дополнительный prepare не сбрасывает
  приоритеты уже работающего видео и не оставляет торрент в upload_mode.
- Anchor и окно чтения принадлежат stream ID. Планировщик строит отдельное
  playback-aware окно для каждого URL и объединяет куски максимальным нужным
  приоритетом. Несколько Range-запросов одного URL сохраняют прежнюю семантику:
  новейший задаёт окно seek, остальные сохраняют блокирующие куски.
- Медиа определяется существующим списком расширений `is_playable_media_path`.
  Видео/аудио сохраняет blocking/critical/playback/tail/readahead; вспомогательные
  файлы, включая SRT, получают низкий приоритет без срочных deadlines. Маленький
  файл помещается в окно целиком; его можно получить обычным GET либо Range.
  Общие физические куски файлов получают наибольший приоритет их потребителей.
- `stop_stream`, expiry и удаление торрента удаляют соответствующие anchors и
  demands и пересчитывают объединённый план. Убран перенос старого плана,
  сохранявший приоритеты закрытого потока, и фоновое продолжение ненужных partial
  кусков в memory mode. Учитывается особенность патченной libtorrent: reset deadline
  возвращает low_priority, поэтому после reset явно восстанавливается приоритет
  нового плана, в том числе нулевой. Остановка одного URL не запускает warm
  quiescence всего торрента, пока остаются другие URL.
- Явный индекс вне metadata возвращает `NUVIO_ENGINE_STATUS_OUT_OF_RANGE`, даже
  при совпадающей filename_hint; автоопределение без индекса сохранено. Для
  существующего допустимого индекса сохраняется прежний приоритет точного hint.

Логический поток живёт до `stop_stream`/expiry: завершение отдельного HTTP
Range-запроса освобождает demand, а anchor сохраняет позицию для следующих Range.
Это позволяет playback продолжать загрузку между запросами. Вызов stop снимает
все принадлежащие URL приоритеты; общий кусок другого живого URL сохраняется.

## Проверки

Хост Linux x86_64, GCC 16.2.1, CMake, Boost 1.86.0 и штатная для Linux
libtorrent 2.0.12 с существующими Nuvio patches:

```sh
cmake -S . -B /tmp/eng2-build -DCMAKE_BUILD_TYPE=Release \
  -DNUVIO_ENGINE_ENABLE_LIBTORRENT=ON \
  -DOPENSSL_INCLUDE_DIR=/usr/include/openssl-3 \
  -DOPENSSL_SSL_LIBRARY=/usr/lib/openssl-3/libssl.so \
  -DOPENSSL_CRYPTO_LIBRARY=/usr/lib/openssl-3/libcrypto.so
cmake --build /tmp/eng2-build -j 4
ctest --test-dir /tmp/eng2-build --output-on-failure
```

Результат: **129 C++ tests, 0 failures**, C API smoke прошёл; 2/2 CTest tests,
17.26 секунды. Первоначальная попытка с системным OpenSSL 4 выявила несовместимые
ASN.1/X509 API старого Linux libtorrent; указание установленного OpenSSL 3 решило
сборку без изменений зависимостей в репозитории.

Новые проверки в существующем C++ каркасе:

- План двух независимых окон видео/серий и субтитров, удаление только одного
  окна, сохранение приоритетов другого, приоритет медиа выше субтитров.
- Неверный индекс с пустым и совпадающим hint.
- C API: локальный multifile torrent, два prepare подряд, два одновременно
  открытых Range-клиента разных файлов, два активных HTTP запроса, остановка
  первого URL при сохранении demand второго.
- `multi_stream_test.cpp`: локальный v1 torrent с настоящими piece hashes,
  libtorrent session на loopback без DHT/LSD/UPnP/NAT-PMP; два асинхронных Range
  клиента разных URL проверяют HTTP 206 и точные байты видео и целого SRT.
  После stop видео повторный Range субтитров также возвращает правильные байты.
  Неполная копия того же торрента проверяет реальные libtorrent piece priorities:
  видео выше SRT, stop видео обнуляет его куски и сохраняет SRT, последний stop
  обнуляет все куски. Этот сценарий нашёл и проверил исправление reset deadline.

Дополнительно была проверена конфигурация без libtorrent: сборка и C smoke
проходят, но общий набор имеет 7 ошибок в существующих disk-cache integration
fixtures, которые вызывают add_torrent при отключённом backend. Новые проверки
планировщика и выбора файла проходят; рабочая конфигурация с backend выше
проходит полностью. Эти fixtures вне области ENG-2 не менялись.

## Android

Сборка использует toolchain и pins из BUILD.md/ENG-1: NDK 29.0.14206865,
CMake 4.1.2, SDK/build-tools 36, JDK 21, Gradle 8.13, Boost 1.86.0,
libtorrent 2.0.16 и OpenSSL 3.5.9. Архив libtorrent проверен по SHA-256
`8463b8d786141c3923dbf54ab34e5c3312af9913b591239cb0e30f66ead34b9b`;
Boost загружен и checksum-verified штатным CMake; OpenSSL и лицензии проверены
штатным `build-android-openssl.sh`.

```sh
cd platform/android
ANDROID_HOME=/home/alternativ/Android/Sdk \
NUVIO_ANDROID_DEPS_ROOT=/tmp/eng2-android-deps \
NUVIO_BUILD_JOBS=8 CMAKE_BUILD_PARALLEL_LEVEL=8 \
./gradlew --no-daemon --no-build-cache --max-workers=1 \
  :engine:compileReleaseKotlin :engine:assembleRelease
```

Здесь `/tmp/eng2-android-deps` содержит проверенные исходники Boost и release
libtorrent, как в runner из BUILD.md. Выполнена одна исходная Gradle сборка и
инкрементальная пересборка после последних исправлений; доказательство
воспроизводимости двумя чистыми сборками из ENG-1 повторно не заявляется.
Исполнение на Android-устройствах и сетевой swarm benchmark не выполнялись.

Результат: все четыре ABI успешно собраны (первый проход 6m 8s, окончательный
проход 28s). Штатный `scripts/verify-android-aar.sh` прошёл: четыре ABI, 16 KiB
ELF load alignment, JNI/C exports, приватная OpenSSL и комплект лицензий.

Локальный AAR: `docs/reports/ENG-2-artifacts/nuvio-engine-android-eng2.aar`,
16 621 524 байта; SHA-256
`450322cad8b89d59e5cf7e01ffc9c315f4d785f84ee15f44f2a3de6242bc434c`.

| ABI | Размер libnuvio_engine.so, байт | SHA-256 |
| --- | ---: | --- |
| arm64-v8a | 11168032 | `a62c7f32e203fb827ef0153511cd87a439241dc21f74cd322c9e02e223b660b9` |
| armeabi-v7a | 7628616 | `6a88a04173db08ea5f5508cd13f647749d976c2a337a86c5901491c23119edcb` |
| x86 | 10952160 | `0cb05bb0c0f2fe2906ef42a93c06aab898041771226fe34f083f355fc8b19ab9` |
| x86_64 | 11656560 | `4da639b88fbf764a133bfece9c0305449377da0d23c36adc09809e835e69f01a` |

Логи в том же локальном каталоге: `android-build.log`,
`android-final-build.log`, `android-verify.log`, `ctest.log`, `cpp-tests.log`.
Сгенерированные артефакты не коммитятся. Публикация и push не выполнялись.
