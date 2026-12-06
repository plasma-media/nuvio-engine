# REV-ENG-1-3 — ревью ENG-1 / ENG-2 / ENG-3 форка nuvio-engine

Ревьюер: независимый, код не менялся. Диапазон `371c9fa..45d61c4` (main), ветка ревью `alternativniy/review-eng-1-3`.
Дата: 2026-12-07. Контракты `docs/agents/tasks/ENG-{1,2,3}.md` в plasma-tv **отсутствуют** (есть только исследование
`docs/research/embedded-torrent-engine.md`, Q8 на строке 446, и отчёты авторов `docs/reports/ENG-{1,2,3}.md`);
критерии приёмки выписаны из отчётов авторов, Q8 и исследования.

## 1. Вердикт

**Merge после правок** (код уже в main; до использования AAR в Plasma TV закрыть P1 и P2 ниже). P0 нет:
краша, потери данных, утечки секрета и сломанной сборки не найдено. Нативные артефакты ENG-1 по происхождению
чистые (хэши и коммиты совпали с первоисточниками, лицензии на месте, строк чужих путей в `.so` нет), загрузчик HTTP
по-прежнему только `127.0.0.1`. Блокируют: (P1) ни один тест не ловит снятие UPnP-проброса при остановке — главное
требование Q8; (P2) воспроизводимость и CI доказаны только для дерева ENG-1, а не для main.

## 2. Критерии приёмки

| Пункт | Статус | Где |
| --- | --- | --- |
| ENG-1: libtorrent 2.0.16 по хэшу и коммиту | выполнено | `cmake/Dependencies.cmake:47-50`; sha256 tarball и SHA тега `v2.0.16` = `0a49da5d…` сверены с GitHub (раздел 4) |
| ENG-1: OpenSSL 3.5.9 по хэшу | выполнено (но есть 3.5.10, F8) | `scripts/build-android-openssl.sh:8-9`; sha256 сверен |
| ENG-1: 16 патчей перенесены без потерь на 2.0.16 | выполнено | `cmake/patches/libtorrent-2.0.16-nuvio.patch`: `git apply --check` + `--reverse --check` на чистом 2.0.16 — OK; различия +/- строк с 16 старыми патчами: 6 строк пробелов/скобок/контекста |
| ENG-1: 4 ABI, 16 KiB, экспорты, частная OpenSSL | выполнено | `scripts/verify-android-aar.sh` на сохранённом AAR ENG-1 и ENG-3: exit 0 |
| ENG-1: лицензии и notices в AAR | выполнено | `classes.jar/META-INF`: LIBTORRENT (sha `34c359bb…` = LICENSE из 2.0.16), TRY_SIGNAL (`18a7c143…` = submodule), OPENSSL (побайтно = `LICENSE.txt` 3.5.9), BOOST, GPL, NOTICES |
| ENG-1: нет путей хоста в бинарниках | выполнено для сборки скриптом; **нет** для dev-рецепта | см. F5; `strings` по ENG-1 AAR: только `/usr/src/nuvio-engine/...` |
| ENG-1: два чистых прогона дают один SHA | частично | сохранённые run1/run2 — один sha `026562a1…` (проверено), но дерево `5bfefc0`, не main; повторить я не мог (F5) |
| ENG-1: CI-рецепт | частично | файл есть, `workflow_dispatch` only, ни разу не запущен (F4) |
| ENG-2: несколько потоков одного торрента | выполнено | `libtorrent_stream_bridge.cpp:421-440` (anchor/route по stream_id), `:1079-1126` (окно на URL); тесты 2 URL проходят на 2.0.16 |
| ENG-2: остановка/expiry/удаление снимают только свои anchors/demands | выполнено в коде, тест удаления не ловит поломку | `:1374` (F7) |
| ENG-2: выбор файла вне metadata → OUT_OF_RANGE | выполнено | `file_selection.cpp:59-61`, `engine_runtime.cpp:115-117`; мутация M7 убита |
| ENG-2: видео/аудио — полный план, вспомогательные — низкий приоритет | частично | работает только для 19 расширений; `.m2ts/.vob/.m4a/.3gp` и fallback `largest_file` получают «вспомогательный» план (F3) |
| ENG-3: выключатель UPnP/NAT-PMP, default true | выполнено | `network_settings.hpp:22-23`, `nuvio_engine.h`, `engine.cpp:385`; M3 и M12 убиты. Передача флага Kotlin→native не тестируется (F6) |
| ENG-3: один постоянный порт | выполнено | `port_mapping.hpp` `persistent_listen_port`, `network_settings.hpp:10-21`; M11 убита |
| ENG-3: удаление проброса при остановке | выполнено в коде, **без теста** | `libtorrent_backend.cpp:555`, `:632` (F1) |
| ENG-3: close ≤ 3 с (исследование, строка 208) | частично | безусловные 2 с на пустом движке (F2) |
| HTTP только 127.0.0.1 | выполнено | `loopback_server.cpp:441` `htonl(INADDR_LOOPBACK)`; `libtorrent_backend.cpp:912` порт HTTP всегда 0 → случайный на loopback |
| Чужие порты: BitTorrent слушает `0.0.0.0:P,[::]:P` | выполнено (по решению Q8) | `network_settings.hpp:19-20`; при занятом порту — F9 |

## 3. Находки

Формат: `важность | вердикт | file:line | сценарий → результат | свидетельство | что исправить`.

### F1 — P1 | ПОДТВЕРЖДЕНО (мутации) | тесты не ловят потерю снятия UPnP-проброса
`src/torrent/libtorrent_backend.cpp:555` (`port_mappings_.stop()`), `:632` (`port_mappings_.mapped(...)` по `portmap_alert`), вызов `stop_port_mapping()` в `shutdown()` на `:534`.
- Сценарий: убрать вызов `port_mappings_.stop()` (M1) или обработку `portmap_alert` (M2) → движок при остановке не вызывает `session.delete_port_mapping`, правила остаются на роутере до истечения аренды.
- Свидетельство: M1 и M2 — полный прогон `nuvio_engine_tests` на libtorrent 2.0.16: единственный упавший тест — несвязанный `…backend_version…"2.0.12.0"`. Тесты `port_mapping_test.cpp` проверяют только класс `PortMappingLifecycle` с fake-колбэком; цепочка «alert → lifecycle → `session_.delete_port_mapping` на shutdown» не вызывается ни одним тестом. Тест «changing a pinned port removes the old rule…» (`port_mapping_test.cpp:43-55`) сам вызывает `old.stop()` и симулирует порядок операций в массиве.
- Steelman: «класс покрыт, склейка тривиальна». Опровержение: именно склейка (два удалённых вызова) и есть требование Q8 («удаление проброса при остановке»), а мутация проходит зелёной.
- Исправить: тест или seam (fake `session`/шлюз), который падает, если при `shutdown()` не вызван delete для всех наблюдавшихся `portmap_alert` и если late-success после `stop()` не удаляется; критерий — мутации M1 и M2 убиваются.

### F2 — P2 | ПОДТВЕРЖДЕНО (измерено) | `close`/`destroy` всегда ждёт ≥ 2 с
`src/torrent/libtorrent_backend.cpp:562-566`: цикл до фиксированного дедлайна 2 с выполняется безусловно, даже при `enable_port_mapping=0` и без единого проброса.
- Сценарий: создать пустой движок и вызвать `nuvio_engine_destroy` → 2050 мс при `enable_port_mapping=0`, 2024 мс при `=1` (`REV-ENG-1-3-evidence/close_time.cpp`, libtorrent 2.0.16, Release). Kotlin `NuvioEngine.close()` (`NuvioEngine.kt:282-297`) синхронно вызывает `nativeDestroy` на потоке вызывающего.
- Свидетельство: исследование строка 208 — после `close()` порт и кеш освобождаются «≤ 3 с»; здесь 2 с съедено до сохранения resume/trim кеша (отдельный цикл ожидания resume-save до 5 с на `:541-546` и `trim_disk_cache_on_shutdown`). README ENG-3 раскрывает «две секунды», но не то, что они безусловны.
- Steelman: «лучше подождать ради снятия правил». Опровержение: при выключателе false и при отсутствии наблюдавшихся/ожидаемых пробросов ждать нечего; закрытие с главного потока (`close()` публичный, не suspend) блокирует его на 2 с на каждом выходе.
- Исправить: ждать только пока есть неподтверждённые удаления и включён проброс; общий бюджет close ≤ 3 с проверять замером.

### F3 — P2 | ВЕРОЯТНО (план подтверждён, живой swarm не гонялся) | «медиа» определяется по расширению из 19 штук
`src/torrent/libtorrent_stream_bridge.cpp:421` (`route.media = is_playable_media_path(file.path)`), `src/scheduler/stream_demand_plan.cpp:151-159` (не-медиа → все куски `readahead`, `deadline_order.clear()`), список `src/torrent/file_selection.cpp:10-14`, fallback `:86` (`largest_file(files,false)`).
- Сценарий: торрент с `BDMV/STREAM/00000.m2ts`, `VTS_01_1.VOB`, `.m4a`, `.3gp` (или любой файл вне списка, выбранный по индексу/hint, либо единственный крупный файл при fallback `largest_file`) → весь файл планируется как субтитры: ни `blocking`, ни `critical`, ни дедлайнов. До ENG-2 любой выбранный файл получал полный план.
- Свидетельство (`REV-ENG-1-3-evidence/media_plan.cpp`, чистый HEAD): `is_playable_media_path` = 0 для `.m2ts/.VOB/.iso/.m4a/.3gp`; план одного читателя 4 ГиБ файла, `media=true`: `deadline_order=3 blocking=1 critical=2 playback=8 tail=1 readahead=40`; `media=false`: `deadline_order=0 … readahead=52`. С нулём дедлайнов `read_piece` запрашивается только watchdog'ом (`reissue_stalled_reads`) после естественной загрузки куска libtorrent в порядке rarest-first с `low_priority` — старт и seek будут ждать произвольно долго (вывод из кода, не замер).
- Steelman: «субтитры и допфайлы надо понижать; список расширений уже существовал». Опровержение: понижение сделано для **любого** файла, которого нет в списке, включая файл, который приложение само явно подготовило как поток; единственный явный запрос не должен деградировать. Автоопределение (`playable_only`) не выберет `.m2ts`, но явный индекс/hint и fallback выберут.
- Исправить: критерий — единственный (или явно запрошенный основной) поток любого расширения получает полный план; демотировать только файл, подготовленный рядом с активным медиа-потоком и распознанный как вспомогательный. Добавить тест на `.m2ts`.

### F4 — P2 | ПОДТВЕРЖДЕНО (факт «не запускался») / ВЕРОЯТНО (причины будущего падения) | CI никогда не запускался и, вероятно, не пройдёт
`.github/workflows/android-aar.yml:3` — только `workflow_dispatch`.
- Факт: `gh api repos/plasma-media/nuvio-engine/actions/runs` → `total_count: 0`; `gh run list` пуст. Пуш CI **не запускает** (в постановке задачи указано обратное — фиксирую расхождение). Диспетчеризацию не выполнял (платные минуты, внешнее действие, не просили).
- Вероятные причины падения при первом запуске: (а) `scripts/verify-android-aar.sh` использует `rg` (`:39,47,52,…`); в списке ПО образа `ubuntu-24.04` (runner-images `Ubuntu2404-Readme.md`) ripgrep нет; без `rg` скрипт падает на первой проверке; (б) `scripts/build-android-aar.py:26-28` останавливается при свободных < 20 ГиБ (`disk_guard`), BUILD.md требует ещё ≥ 15 ГиБ сверху; свободное место стандартного hosted-runner я не измерял, но сумма 35 ГиБ выглядит нереалистичной; (в) `java-version: '21.0.13.1+2'` для `temurin` — не проверено, что `setup-java` разрешит такую четырёхкомпонентную версию (Adoptium API отдаёт `21.0.13+100000002.0.LTS`), а доказательство ENG-1 получено на Arch OpenJDK, не на Temurin. Для (а) и (б) подтверждение только чтением; (в) — вопрос.
- Исправить: один успешный dispatch-прогон на пустом runner с двумя совпавшими SHA; установка `ripgrep` (или переход на `grep -E`) и очистка диска до guard в самом workflow.

### F5 — P2 | ПОДТВЕРЖДЕНО | воспроизводимость и происхождение доказаны для дерева ENG-1, а не для main
- ENG-1 хэши (`026562a1…`, четыре `.so`) относятся к `5bfefc0`; native-код ENG-2/ENG-3 (`libtorrent_backend.cpp`, `libtorrent_stream_bridge.cpp`, `network_settings.hpp`, `port_mapping.hpp`, JNI) в них не входит. Дерево main == `eng-3` (`git diff bf5f1e8 45d61c4` пуст), но AAR ENG-3 (`4bdbf029…`, 16 669 251 байт) собран **dev-рецептом BUILD.md** (один раз, без `build-android-aar.py`, без canonical-ZIP; авторы это прямо пишут в `docs/reports/ENG-2.md`/`ENG-3.md`).
- Dev-артефакт не воспроизводим: в `libnuvio_engine.so` (arm64-v8a, x86_64) зашиты строки вида `/usr/src/nuvio-engine/platform/android/engine/.cxx/RelWithDebInfo/3c625s1v/arm64-v8a/_deps/nuvio_boost-src/boost/asio/…` — хэш каталога AGP попал в бинарник (`strings`; в ENG-1 AAR этого нет, там `.deps/android-sources/…`). Отчёт ENG-1 сам показывает, что хэши AGP различаются между деревьями (`4n2h6w61` vs `3k4z5s16`).
- `scripts/build-android-aar.py:121` копирует **рабочее дерево** (`shutil.copytree(ROOT, …)`), а не коммит; `build-results.json` не содержит git SHA и состояния дерева → результат нельзя привязать к коммиту.
- Доказательства (`build-results.json`, логи, AAR) лежат в игнорируемых каталогах чужих worktree (`/home/alternativ/orca/workspaces/nuvio-engine/eng-1/docs/reports/ENG-1-artifacts/…`); `.gitignore:39` `/docs/` — в репозитории остались только `.md` отчёты.
- Наследуем: версия во всех AAR одна — `0.1.7` (`build.gradle.kts:69`), как у апстрима; BUILD.md просит «не подменять апстримный бинарник», но ни Maven-версия, ни `nuvio_engine_version_string`, ни User-Agent не отличают форк (вывод по чтению).
- Что я проверил сам: sha256 сохранённых AAR ENG-1 run1/run2 (оба `026562a1…`), ENG-2 (`450322ca…`), ENG-3 (`4bdbf029…`) — совпали с отчётами; verify-скрипт на ENG-1 и ENG-3: exit 0.
- Исправить: прогнать `build-android-aar.py` на коммите main (чистое дерево; сохранить SHA коммита и результаты в репозитории или артефакт-хранилище), записывать git SHA и `git status --porcelain` в `build-results.json`; пометить dev-AAR как невоспроизводимый или передавать `NUVIO_ANDROID_DEPS_ROOT` и в dev-рецепте.

### F6 — P2 | ПОДТВЕРЖДЕНО (мутация MK2) | передача выключателя UPnP в native не тестируется на JVM/Android
`platform/jvm/src/main/kotlin/com/nuvio/engine/internal/JnaNuvioNativeApi.kt:39` (`enablePortMapping = if (config.enablePortMapping) 1 else 0`), аналог `platform/android/engine/src/main/cpp/jni_bridge.cpp:156`.
- Сценарий: JNA всегда шлёт `1` → приложение не может выключить UPnP/NAT-PMP, «выключатель в настройках» (Q8) молча не работает.
- Свидетельство: MK2 (`enablePortMapping = 1`) — `./gradlew test` в `platform/jvm`: exit 0, 24 теста, мутация ВЫЖИЛА. `JnaNativeLayoutTest` проверяет только размер структуры (104), не значения. C++ тесты проверяют C API напрямую.
- Исправить: тест, фиксирующий отображение `enablePortMapping=false` → `NativeConfig.enablePortMapping == 0` (и аналог для JNI), убивающий MK2.

### F7 — P2 | ПОДТВЕРЖДЕНО (мутации M9, M10) | очистка при удалении торрента и снятие `upload_mode` у второго prepare не покрыты тестами
- `src/torrent/libtorrent_stream_bridge.cpp:1374` (`erase_if(anchors, … torrent_id == id)`). M10 (`anchors.erase(id)` — старый ключ) → весь набор тестов, кроме версии, зелёный. Последствие мутации: anchors закрытых потоков удаляемого торрента остаются в `anchors` (ключ теперь stream_id), `recompute_schedule(id)` перебирает их со старым handle; `stop_stream` их стёр бы, но route уже удалён. Утечка/«призрачные» окна — ровно тот класс дефектов, ради которого ENG-2 перенёс ключ на stream_id.
- `src/torrent/libtorrent_backend.cpp:405` (`unset_flags(upload_mode)` при втором prepare). M9 выжила. Заявлено в отчёте ENG-2 («не оставляет торрент в upload_mode»). Оговорка: в нормальной последовательности ветка `has_stream_for_torrent` достижима только при уже снятом `upload_mode`, поэтому M9 близка к эквивалентной; вес низкий.
- Исправить: тест «удаление торрента с двумя живыми потоками → `anchors`/окна пусты, `recompute` не трогает мёртвый handle» (уничтожает M10).

### F8 — P3 | ПОДТВЕРЖДЕНО | пин OpenSSL 3.5.9 устарел
- 2026-12-01 14:29 UTC вышел `openssl-3.5.10` (GitHub release): «security patch release», 11 CVE, максимум Low (AES-GCM-SIV, AES-SIV, QUIC, PEM_X509_INFO_read_bio_ex, CMS_encrypt…). BUILD.md пишет «3.5.9, latest 3.5 LTS as checked 2026-12-01» — на момент ревью (2026-12-07) утверждение неверно.
- Достижимость в движке по чтению не показана (QUIC/CMS/SIV не используются), поэтому P3.
- Исправить: обновить пин и sha256, перепрогнать воспроизводимую сборку.

### F9 — P3 | ПОДТВЕРЖДЕНО (поведение libtorrent) | при занятом постоянном порту BitTorrent молча теряет входящие IPv4
`src/torrent/network_settings.hpp:18-21` (`max_retry_port_bind=0`, `listen_system_port_fallback=false`), `libtorrent_backend.cpp` не обрабатывает `listen_failed_alert` (grep по `src/torrent`: только `portmap_alert`). README документирует «occupied ports never fall back».
- Свидетельство (`REV-ENG-1-3-evidence/bindfail.cpp`, те же ключи): порт занят другим процессом → `listening on 127.0.0.1:35035 … failed: [sock_bind] [TCP] Address already in use`, то же для wlan0 и docker-bridge; IPv6 поднялся → `session.listen_port()=35035 is_listening=1`. Приложение/логи не получают события; порт выбирается `bind(0)` из эфемерного диапазона, где его могут занять исходящие соединения других приложений.
- Исправить: пробрасывать `listen_failed_alert` как диагностическое событие движка; рассмотреть выбор порта вне эфемерного диапазона.

### F10 — P3 | ПОДТВЕРЖДЕНО | проверка утечки путей в `verify-android-aar.sh` привязана к одному автору
`scripts/verify-android-aar.sh:115` ищет `/home/alternativ/`; путь `/home/runner/…` или `/Users/…` другого сборщика пройдёт незамеченным — защита от главной цели ENG-1 работает только на машине автора. Исправить: общий шаблон `/home/|/Users/|/tmp/` с исключением известных строк NDK.

### F11 — P3 | ПОДТВЕРЖДЕНО | тестовый набор жёстко привязан к libtorrent 2.0.12 и ни разу не гонялся на поставляемой 2.0.16
`tests/engine_api_test.cpp:271` ожидает `"2.0.12.0"`. Авторы гоняли host-тесты (129/136 тестов) только на 2.0.12 (Linux-пин), а Android собирает 2.0.16 — поведение приоритетов/дедлайнов ENG-2/3 на отгружаемой версии тестами не проверялось. Я собрал host-набор против 2.0.16 с тем же патчем: 136 тестов, **1 падение** — именно эта проверка версии; все тесты ENG-2/ENG-3 (включая реальный libtorrent-сценарий приоритетов) зелёные. Исправить: версия из `lt::version()` вместо литерала, добавить 2.0.16-прогон в CI.

## 4. Прогоны

| Что | Команда | Результат |
| --- | --- | --- |
| CI | `gh api repos/plasma-media/nuvio-engine/actions/runs`; `gh run list --repo plasma-media/nuvio-engine` | `total_count: 0`, пусто, exit 0 |
| Пины ENG-1 | `gh api repos/arvidn/libtorrent/git/ref/tags/v2.0.16`; релизы libtorrent/openssl `digest`; `sha256sum` скачанных `lt.tgz`, `ossl.tgz`, `boost.tbz2` | SHA тега `0a49da5d…` ✓; `8463b8d7…` ✓; `603f5602…` ✓; Boost `1bed88e4…` ✓ |
| Actions-пины | `gh api repos/actions/{checkout,setup-java}/git/refs/tags` | SHA `11d5960a…` = v4.4.0/v4, `cf277c60…` = v4.9.1/v4 ✓ |
| Патчи | `git apply --check`/`--reverse --check` libtorrent-2.0.16-nuvio.patch на 2.0.16; `--unidiff-zero --check` openssl-3.5.9 patch на 3.5.9 | exit 0 оба |
| Лицензии | `sha256sum` LICENSE (libtorrent 2.0.16, try_signal), `cmp` OpenSSL LICENSE.txt с META-INF | совпали |
| Артефакты | `sha256sum` AAR ENG-1 run1/run2, ENG-2, ENG-3 | как в отчётах авторов |
| verify | `ANDROID_HOME=~/Android/Sdk scripts/verify-android-aar.sh <aar>` (ENG-1 run1, ENG-3) | exit 0, «verified four Android ABIs and 16 KiB ELF alignment», 0,41 с |
| Строки `.so` | `strings -a` по ENG-1 и ENG-3 AAR | ENG-1: только `/usr/src/nuvio-engine/.deps/…`, `OpenSSL 3.5.9 29 Sep 2026`, `libtorrent/2.0.16.0`; ENG-3: путь с `.cxx/RelWithDebInfo/3c625s1v` (F5) |
| Host build (2.0.16) | `cmake -S . -B <b> -G Ninja -DCMAKE_BUILD_TYPE=Release -DNUVIO_ENGINE_BUILD_TESTS=ON -DNUVIO_ENGINE_ENABLE_LIBTORRENT=ON -DOPENSSL_*=/usr/lib/openssl-3… -DFETCHCONTENT_SOURCE_DIR_NUVIO_BOOST=… -DFETCHCONTENT_SOURCE_DIR_NUVIO_LIBTORRENT=<2.0.16 с применённым патчем>`; `cmake --build -j10` | configure exit 0; сборка 1:30 мин, exit 0 |
| Host tests | `ctest --output-on-failure` | 81,9 с; `nuvio_engine_tests`: 136 тестов, 1 падение (`…protocol backend availability…"2.0.12.0"`); `nuvio_engine_c_api_smoke` PASS (4,09 с); CTest 1 из 2 failed |
| JVM | `platform/jvm: ./gradlew --offline --no-daemon -I init21.gradle test` (JDK 21 вместо отсутствующего 17, как у автора) | exit 0, 24 теста, 3 skipped (= отчёт ENG-3) |
| Замер close | `REV-ENG-1-3-evidence/close_time` | 2050 мс (mapping=0), 2024 мс (mapping=1) |
| План | `REV-ENG-1-3-evidence/media_plan` | см. F3 |
| Bind | `REV-ENG-1-3-evidence/bindfail` | см. F9 |
| `git diff --check 371c9fa..HEAD` (кроме patches) | | exit 0 |

## 5. Мутации

Прогон: правка → `cmake --build` → `tests/nuvio_engine_tests` (136 тестов; во всех строках ниже «+1» = базовое падение версии 2.0.12.0) → `git checkout -- src`.

| # | Мутация | Результат |
| --- | --- | --- |
| M1 | `port_mappings_.stop();` закомментирован (`libtorrent_backend.cpp:555`) | **ВЫЖИЛА** (F1) |
| M2 | ветка `portmap_alert` → `static_cast<void>(mapping)` (`:632`) | **ВЫЖИЛА** (F1) |
| M3 | `enable_upnp` всегда `true` (`network_settings.hpp`) | убита: «port mapping toggle controls both libtorrent protocols…» |
| M4 | `PortSessionLease` не отклоняет второй engine | убита: «replacement session waits…», «C API persists the BitTorrent port…» |
| M5 | `stop_stream` без `!has_stream_for_torrent` во внешнем `if` | выжила — **эквивалентная**: `mark_warm` и `set_flags` имеют собственные те же проверки (двойная защита) |
| M6 | `reset_deadline` восстанавливает `low_priority` вместо `dont_download` | убита: «two loopback Range clients…» (реальные приоритеты) |
| M7 | индекс вне диапазона принимается | убита: «C API prepares two files concurrently and rejects an invalid explicit index» + ещё 1 |
| M8 | субтитры не понижаются до `readahead` | убита: «each URL retains its playback window…», «two loopback…» |
| M9 | второй prepare не снимает `upload_mode` | **ВЫЖИЛА** (F7, близка к эквивалентной) |
| M10 | `remove_torrent` чистит `anchors.erase(id)` вместо поиска по torrent_id | **ВЫЖИЛА** (F7) |
| M11 | повреждённый `listen-port` → `choose()` вместо исключения | убита: «corrupt saved port fails…» |
| M12 | `max_retry_port_bind=10` | убита: «port mapping toggle…» |
| MK1 | JVM: сохранённый порт не читается | убита: `PersistentListenPortTest` |
| MK2 | JVM: `enablePortMapping = 1` всегда (JNA) | **ВЫЖИЛА** (F6) |

Итог: 14 мутаций — убито 8 (M3, M4, M6, M7, M8, M11, M12, MK1), выжило 5 (M1, M2, M9, M10, MK2), эквивалентная 1 (M5).

## 6. Визуальная проверка

Не применима (нет UI/макетов).

## 7. Честность отчётов авторов

| Заявление | Факт |
| --- | --- |
| ENG-1: два AAR идентичны, 4 `.so` совпали | проверено: сохранённые файлы run1/run2 побайтно один sha `026562a1…`; повторную сборку не выполнял (F5, раздел 9) |
| ENG-1: «16 патчей сохраняют каждую добавленную и удалённую строку» | почти: мультимножества +/- строк различаются на 6 строк (пробел, скобка, перенос `#if`, `have_piece`-строка стала контекстом); патч применяется, семантику не сверял построчно |
| ENG-1: workflow «не запускался» | верно (0 запусков); но постановка ревью считала, что пуш его запускает — не запускает (`workflow_dispatch`) |
| ENG-1: нет путей хоста в бинарниках | верно для AAR ENG-1; ложно для dev-сборок ENG-2/ENG-3 (хэш AGP в строках, F5); проверка в скрипте — только `/home/alternativ/` (F10) |
| ENG-1: OpenSSL 3.5.9 «latest LTS 2026-12-01» | на 2026-12-07 неверно: 3.5.10 вышел 2026-12-01 14:29 UTC (F8) |
| ENG-2: «129 тестов, 0 падений» (host, 2.0.12) | не воспроизводил на 2.0.12; на 2.0.16 в текущем main 136 тестов, 1 падение (литерал версии) |
| ENG-2: «воспроизводимость не заявляется» | честно; но тем самым main не имеет воспроизводимого хэша (F5) |
| ENG-3: «136 тестов, 0 падений; JVM 24, 3 skipped» | JVM 24/3 skipped — совпало; 136 — совпало по числу, на 2.0.16 одно ожидаемое падение (F11) |
| ENG-3: «тест lifecycle: shutdown удаляет handles, late success удаляется» | тест проверяет класс-помощник; интеграция в backend не покрыта (M1/M2 выжили, F1) |
| ENG-3: «Android 7 unit tests, SHA AAR `4bdbf029…`» | SHA AAR и успех verify — совпали; Android unit tests я не запускал |
| ENG-3: «удаление на недоступном роутере best effort, до 2 секунд» | верно, но 2 с безусловны (F2) |

## 8. Вопросы и вне объёма

Вопросы (без доказательства):
- Q1. Нужен ли `listen_port` ABI-семантика «раньше HTTP, теперь BitTorrent» для существующих C-клиентов: явный порт теперь открывает проброс на роутере. Задокументировано в `nuvio_engine.h` и README; потребители Plasma TV передают 0?
- Q2. Повреждённый `listen-port` навсегда ломает создание движка (`INITIALIZATION_FAILED`/`NumberFormatException`) — кто и как чинит состояние? Документировано как fail-closed.
- Q3. Порядок дедлайнов и `cold` в объединённом плане зависит от лексикографического порядка случайных `stream_id` (`stream_demand_plan.cpp:149,169`). Влияние ограничено (`deadline_for` ≤ 2000 мс), но недетерминировано.
- Q4. `enforce_retention` (`libtorrent_stream_bridge.cpp:1681-1760`) считает окно «позади» от одного anchor, а `retained` — по всему торренту; поведение двух потоков при превышении бюджета не проверялось.
- Q5. `java-version: '21.0.13.1+2'` в `setup-java` (temurin) разрешится ли.

Вне объёма (одной строкой): сборки Apple/Linux/Windows сохраняют libtorrent 2.0.12 и OpenSSL 3.5.7 — не проверялись; `deps/asio-gnutls` попадает в tarball, но не собирается.

## 9. Что не проверено и почему

- Повторная воспроизводимая сборка (`build-android-aar.py`, два прогона, ≈ 15 ГиБ сверху + порог 20 ГиБ): на `/home` свободно 29 ГиБ, прогон нарушил бы собственный `disk_guard` и съел общий диск; поэтому проверены сохранённые артефакты, а не пересборка.
- Android Kotlin unit tests (`:engine:testReleaseUnitTest`): тяжёлая сборка NDK; JVM-копия `PersistentListenPortTest` и layout-тест прогнаны.
- CI `workflow_dispatch`: внешнее действие, платные минуты; не запускал.
- Физический роутер, устройство, эмулятор, реальный swarm, `ss -ltn`: не использовались (в т. ч. не подтверждено фактическое снятие маппинга на реальном UPnP-шлюзе и реальное поведение F3).
- Host-прогон на libtorrent 2.0.12 (как у авторов): не воспроизводил.
- Кросс-хостовая воспроизводимость (другой JDK/машина): не проверялась и авторами не заявлена.

## 10. Приложение

Скрипты и сырые измерения: `docs/reviews/REV-ENG-1-3-evidence/` (`close_time.cpp`, `media_plan.cpp`, `bindfail.cpp`, `mut.py`, `runmuts.sh`, `README.md`). Коммитятся отдельно от отчёта (`git add -f`: каталог `docs/` в `.gitignore`).
